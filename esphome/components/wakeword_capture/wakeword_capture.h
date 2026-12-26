#pragma once

#ifdef USE_ESP32

#include "esphome/components/audio/audio_transfer_buffer.h"
#include "esphome/components/microphone/microphone_source.h"
#include "esphome/components/ring_buffer/ring_buffer.h"
#include "esphome/core/component.h"

#include <atomic>
#include <memory>
#include <string>

namespace esphome::wakeword_capture {

class WakewordCapture final : public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_CONNECTION; }

  void set_microphone_source(microphone::MicrophoneSource *source) { this->microphone_source_ = source; }
  void set_target(const std::string &host, uint16_t port) {
    this->host_ = host;
    this->port_ = port;
  }

  void start();
  void stop();
  bool is_capturing() const { return this->capturing_; }

 protected:
  bool open_();
  void close_();
  void send_available_();

  microphone::MicrophoneSource *microphone_source_{nullptr};
  std::string host_;
  uint16_t port_{9910};

  std::unique_ptr<audio::RingBufferAudioSource> audio_source_;
  std::weak_ptr<ring_buffer::RingBuffer> ring_buffer_;

  int sock_{-1};
  bool capturing_{false};
  uint32_t seq_{0};
  std::atomic<uint32_t> dropped_bytes_{0};
  uint32_t send_errors_{0};
  uint32_t last_report_ms_{0};
  // Staging buffer: the ring buffer exposes chunks of any size; packets are fixed-size.
  uint8_t staging_[1024];
  size_t staged_{0};
};

}  // namespace esphome::wakeword_capture

#endif
