// Copy this file to lfl_secrets.h (git-ignored) in this folder and set your own values. The sketch
// builds with this example when lfl_secrets.h is missing, but its LoRa key is public.
#pragma once
#include <stdint.h>
#include "lfl_lora.h"

// The PIN you type from your phone (`pin <code>`) before changing a setting: 4-20 printable
// characters, no spaces.
constexpr char kSettingsPin[] = "246813";

// Signs every LoRa packet both ways. The bridge's secrets.yaml holds the same 16 bytes as
// lfl_lora_key: 32 hex digits, in this order (README: "The LoRa key").
constexpr uint8_t kLoraKey[lfl::kLoraKeyLen] = {0x2c, 0xb2, 0x9e, 0x09, 0xe3, 0xb1, 0x8a, 0x91,
                                                0x59, 0xb0, 0x69, 0x21, 0x5e, 0x42, 0x36, 0x62};
