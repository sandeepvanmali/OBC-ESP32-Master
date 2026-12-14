#include "wokwi-api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
  CHANNELS = 4,
  CHANNEL_CAPACITY = 65536,
  HEADER_SIZE = 3,
  MAX_WIRE_LENGTH = 65535,
  CMD_STATUS = 0,
  CMD_READ = 1,
  ACK_OK = 0,
  ACK_ERROR = 1,
  ACK_INVALID = 3,
};

typedef struct {
  uint32_t occupancy;
  uint32_t read_position;
} channel_t;

typedef struct {
  pin_t miso;
  spi_dev_t spi;
  uint8_t address;
  channel_t channels[CHANNELS];

  bool selected;
  bool sending_response;
  uint32_t transferred;
  uint8_t command[4]; // A fourth complete byte makes the command invalid.

  uint32_t response_size;
  uint8_t response_channel;
  uint32_t pending_read;
  uint8_t response[HEADER_SIZE + MAX_WIRE_LENGTH];
} chip_t;

static uint8_t payload_byte(const chip_t *chip, uint8_t channel, uint32_t position) {
  return (uint8_t)(position ^ (position >> 8) ^ (position >> 16) ^
                   (position >> 24) ^ (chip->address * 61u + channel * 17u));
}

static void prepare_response(chip_t *chip) {
  if (chip->transferred == 0) {
    return;
  }

  const uint8_t header = chip->command[0];
  const uint8_t address = header >> 6;
  const uint8_t channel = (header >> 4) & 3;
  const uint8_t command = (header >> 2) & 3;
  const uint8_t flags = header & 3;
  const channel_t *source = &chip->channels[channel];
  uint32_t length = 0;
  uint8_t ack = ACK_INVALID;

  if (address == chip->address && flags == 0) {
    if (command == CMD_STATUS && chip->transferred == 1) {
      ack = ACK_OK;
      length = source->occupancy > MAX_WIRE_LENGTH ? MAX_WIRE_LENGTH : source->occupancy;
    } else if (command == CMD_READ && chip->transferred == HEADER_SIZE) {
      const uint32_t requested = ((uint32_t)chip->command[1] << 8) | chip->command[2];
      if (requested != 0 && requested <= source->occupancy) {
        ack = ACK_OK;
        length = requested;
        chip->pending_read = requested;
        chip->response_channel = channel;
        for (uint32_t i = 0; i < requested; ++i) {
          chip->response[HEADER_SIZE + i] = payload_byte(chip, channel, source->read_position + i);
        }
      } else {
        ack = ACK_ERROR;
      }
    }
  }

  chip->response[0] = (chip->address << 6) | (channel << 4) | (ack << 2);
  chip->response[1] = (uint8_t)(length >> 8);
  chip->response[2] = (uint8_t)length;
  chip->response_size = HEADER_SIZE + chip->pending_read;
}

static void spi_done(void *user_data, uint8_t *buffer, uint32_t count) {
  chip_t *chip = user_data;
  (void)buffer;
  // Called on buffer completion or spi_stop(). Remember a full buffer even
  // if a subsequent stop reports zero additional bytes.
  if (count > chip->transferred) {
    chip->transferred = count;
  }
}

static void cs_changed(void *user_data, pin_t pin, uint32_t value) {
  chip_t *chip = user_data;
  (void)pin;

  if (value == LOW) {
    chip->selected = true;
    chip->transferred = 0;
    chip->sending_response = chip->response_size != 0;
    if (chip->sending_response) {
      spi_start(chip->spi, chip->response, chip->response_size);
    } else {
      memset(chip->command, 0, sizeof(chip->command));
      spi_start(chip->spi, chip->command, sizeof(chip->command));
    }
    return;
  }

  if (!chip->selected) {
    return;
  }
  spi_stop(chip->spi);
  pin_mode(chip->miso, INPUT);
  chip->selected = false;

  if (chip->sending_response) {
    if (chip->pending_read != 0 && chip->transferred == chip->response_size) {
      channel_t *channel = &chip->channels[chip->response_channel];
      channel->occupancy -= chip->pending_read;
      channel->read_position += chip->pending_read;
    }
    // An aborted response is discarded. A new READ can request the same bytes.
    chip->pending_read = 0;
    chip->response_size = 0;
  } else {
    prepare_response(chip);
  }
}

void chip_init(void) {
  chip_t *chip = calloc(1, sizeof(*chip));
  if (!chip) {
    return;
  }

  chip->address = (uint8_t)(attr_read(attr_init("slaveAddress", 0)) & 3u);
  const char *const occupancy_attrs[CHANNELS] = {
    "channel0Occupancy", "channel1Occupancy", "channel2Occupancy", "channel3Occupancy",
  };
  for (uint8_t channel = 0; channel < CHANNELS; ++channel) {
    const uint32_t occupancy = attr_read(attr_init(occupancy_attrs[channel], channel == 2 ? 528 : 0));
    chip->channels[channel].occupancy = occupancy > CHANNEL_CAPACITY ? CHANNEL_CAPACITY : occupancy;
  }

  chip->miso = pin_init("MISO", INPUT);
  const spi_config_t spi_config = {
    .sck = pin_init("SCLK", INPUT),
    .mosi = pin_init("MOSI", INPUT),
    .miso = chip->miso,
    .mode = 0,
    .done = spi_done,
    .user_data = chip,
  };
  chip->spi = spi_init(&spi_config);

  const pin_t cs = pin_init("CS", INPUT_PULLUP);
  const pin_watch_config_t cs_watch = {
    .edge = BOTH,
    .pin_change = cs_changed,
    .user_data = chip,
  };
  pin_watch(cs, &cs_watch);
}
