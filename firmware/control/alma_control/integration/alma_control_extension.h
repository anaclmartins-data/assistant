// Alma product-control extension header (SDK product-integration hook).
// Included by the SDK's main/noise_control.cpp after its own headers.
// Declares the registration function and defines the macro the SDK calls
// to add Alma's commands to link.register's commands_v2 (so they appear in
// device.describe and Muse can invoke them over the tunnel).
#pragma once

static void alma_register_commands(cJSON *commands);
#define PRODUCT_CONTROL_REGISTER_COMMANDS alma_register_commands
