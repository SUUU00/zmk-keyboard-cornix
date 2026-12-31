# SPDX-License-Identifier: MIT

target_sources_ifdef(CONFIG_CORNIX_PROFILE_LAYER app PRIVATE src/profile_layer.c)

# Behaviors that run on the central (left) half only
if((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  target_sources(app PRIVATE src/mac_key.c)
endif()

# LED status, on both halves (see rgbled_widget/README.md)
zephyr_include_directories(rgbled_widget/include)
target_sources_ifdef(CONFIG_RGBLED_WIDGET app PRIVATE rgbled_widget/src/widget.c)
target_sources_ifdef(CONFIG_ZMK_BEHAVIOR_RGBLED_WIDGET app PRIVATE rgbled_widget/src/behavior_rgbled_widget.c)
