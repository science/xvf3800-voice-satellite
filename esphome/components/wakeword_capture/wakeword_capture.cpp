#include "wakeword_capture.h"

#ifdef USE_ESP32

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <lwip/inet.h>
#include <lwip/sockets.h>

#include <algorithm>
#include <cstring>

namespace esphome::wakeword_capture {

ESPHOME_LOG_TAG(TAG, "wakeword_capture");

// 500 ms of 16 kHz int16 mono: absorbs main-loop jitter. Overflow is counted, never silent.
static const uint32_t RING_BUFFER_MS = 500;
static const uint32_t MAX_FILL_MS = 64;
static const size_t SAMPLES_PER_PACKET = 512;
static const size_t HEADER_BYTES = 16;
static const int MAX_PACKETS_PER_LOOP = 8;
static const uint32_t REPORT_INTERVAL_MS = 10000;

void WakewordCapture::dump_config() {
  ESP_LOGCONFIG(TAG,
                "Wake word capture:\n"
                "  Target: %s:%u\n"
                "  Packet: %u samples",
                this->host_.c_str(), this->port_, (unsigned) SAMPLES_PER_PACKET);
}

void WakewordCapture::setup() {
  this->microphone_source_->add_data_callback([this](const microphone::AudioCapture &capture) {
    std::shared_ptr<ring_buffer::RingBuffer> rb = this->ring_buffer_.lock();
    if (rb == nullptr)
      return;
    size_t written = rb->write((void *) capture.data.data(), capture.data.size());
    if (written < capture.data.size())
      this->dropped_bytes_ += capture.data.size() - written;
  });
}

bool WakewordCapture::open_() {
  const auto &info = this->microphone_source_->get_audio_stream_info();
  const size_t frame = info.frames_to_bytes(1);
  const size_t rb_size = (info.ms_to_bytes(RING_BUFFER_MS) / frame) * frame;
  std::shared_ptr<ring_buffer::RingBuffer> rb = ring_buffer::RingBuffer::create(rb_size);
  if (rb == nullptr) {
    ESP_LOGE(TAG, "Ring buffer allocation failed");
    return false;
  }
  this->audio_source_ = audio::RingBufferAudioSource::create(rb, info.ms_to_bytes(MAX_FILL_MS), (uint8_t) frame);
  if (this->audio_source_ == nullptr) {
    ESP_LOGE(TAG, "Audio source allocation failed");
    return false;
  }
  this->ring_buffer_ = rb;

  this->sock_ = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (this->sock_ < 0) {
    ESP_LOGE(TAG, "socket() failed: %d", errno);
    this->audio_source_.reset();
    return false;
  }
  int flags = lwip_fcntl(this->sock_, F_GETFL, 0);
  lwip_fcntl(this->sock_, F_SETFL, flags | O_NONBLOCK);
  return true;
}

void WakewordCapture::close_() {
  this->audio_source_.reset();  // releases the ring buffer; the callback then sees nullptr
  if (this->sock_ >= 0) {
    lwip_close(this->sock_);
    this->sock_ = -1;
  }
}

void WakewordCapture::start() {
  if (this->capturing_)
    return;
  if (!this->open_())
    return;
  this->seq_ = 0;
  this->staged_ = 0;
  this->dropped_bytes_ = 0;
  this->send_errors_ = 0;
  this->last_report_ms_ = millis();
  this->microphone_source_->start();
  this->capturing_ = true;
  ESP_LOGI(TAG, "Capture started -> %s:%u", this->host_.c_str(), this->port_);
}

void WakewordCapture::stop() {
  if (!this->capturing_)
    return;
  this->microphone_source_->stop();
  this->capturing_ = false;
  this->close_();
  ESP_LOGI(TAG, "Capture stopped after %u packets (%u bytes dropped on device, %u send errors)",
           (unsigned) this->seq_, (unsigned) this->dropped_bytes_.load(), (unsigned) this->send_errors_);
}

void WakewordCapture::send_available_() {
  const auto &info = this->microphone_source_->get_audio_stream_info();
  const size_t payload = SAMPLES_PER_PACKET * sizeof(int16_t);
  static_assert(sizeof(staging_) == SAMPLES_PER_PACKET * sizeof(int16_t), "staging buffer must hold one packet");
  uint8_t packet[HEADER_BYTES + SAMPLES_PER_PACKET * sizeof(int16_t)];

  struct sockaddr_in dest {};
  dest.sin_family = AF_INET;
  dest.sin_port = htons(this->port_);
  inet_pton(AF_INET, this->host_.c_str(), &dest.sin_addr);

  int sent = 0;
  // Drain whatever the ring buffer exposes, in chunks of any size, into the staging buffer.
  for (int guard = 0; guard < 64 && sent < MAX_PACKETS_PER_LOOP; guard++) {
    if (this->audio_source_->available() == 0)
      this->audio_source_->fill(0);  // never block the main loop
    const size_t avail = this->audio_source_->available();
    if (avail == 0)
      return;
    const size_t take = std::min(avail, payload - this->staged_);
    memcpy(this->staging_ + this->staged_, this->audio_source_->data(), take);
    this->audio_source_->consume(take);
    this->staged_ += take;
    if (this->staged_ < payload)
      continue;

    const uint32_t seq = this->seq_;
    const uint32_t dropped = this->dropped_bytes_.load();
    const uint16_t rate = (uint16_t) info.get_sample_rate();
    const uint16_t count = SAMPLES_PER_PACKET;
    memcpy(packet + 0, "WWC1", 4);
    memcpy(packet + 4, &seq, 4);
    memcpy(packet + 8, &dropped, 4);
    memcpy(packet + 12, &rate, 2);
    memcpy(packet + 14, &count, 2);
    memcpy(packet + HEADER_BYTES, this->staging_, payload);
    this->staged_ = 0;
    this->seq_++;
    sent++;
    if (lwip_sendto(this->sock_, packet, sizeof(packet), 0, (struct sockaddr *) &dest, sizeof(dest)) < 0)
      this->send_errors_++;
  }
}

void WakewordCapture::loop() {
  if (!this->capturing_ || this->audio_source_ == nullptr)
    return;
  if (!this->microphone_source_->is_running())
    return;  // the microphone is still starting
  this->send_available_();
  const uint32_t now = millis();
  if (now - this->last_report_ms_ >= REPORT_INTERVAL_MS) {
    this->last_report_ms_ = now;
    ESP_LOGD(TAG, "Capturing: %u packets, %u bytes dropped on device, %u send errors", (unsigned) this->seq_,
             (unsigned) this->dropped_bytes_.load(), (unsigned) this->send_errors_);
  }
}

}  // namespace esphome::wakeword_capture

#endif
