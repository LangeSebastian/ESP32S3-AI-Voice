#include "pmu.h"

#include "driver/i2c_master.h"
#include "src/codec_board/codec_board.h"
#include "src/codec_board/codec_init.h"

static i2c_master_dev_handle_t pmu = nullptr;

bool pmuBegin() {
  set_codec_board_type("S3_ePaper_1_69");
  if (init_i2c(0) != 0) return false;

  i2c_device_config_t config = {};
  config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  config.device_address = 0x34;
  config.scl_speed_hz = 100000;
  auto bus = static_cast<i2c_master_bus_handle_t>(get_i2c_bus_handle(0));
  return bus && i2c_master_bus_add_device(bus, &config, &pmu) == ESP_OK;
}

bool pmuUpdate(uint8_t reg, uint8_t mask, uint8_t value) {
  constexpr int TIMEOUT_MS = 100;
  uint8_t old;
  if (!pmu || i2c_master_transmit_receive(pmu, &reg, 1, &old, 1, TIMEOUT_MS) != ESP_OK) return false;
  const uint8_t message[] = {reg, uint8_t((old & ~mask) | (value & mask))};
  return i2c_master_transmit(pmu, message, sizeof(message), TIMEOUT_MS) == ESP_OK;
}
