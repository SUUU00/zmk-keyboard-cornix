# SPDX-License-Identifier: MIT

zephyr_include_directories(include)

target_sources_ifdef(CONFIG_CORNIX_PROFILE_LAYER app PRIVATE src/profile_layer.c)

# Behaviors that run on the central (left) half only
if((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  target_sources(app PRIVATE src/win_cmd.c)
endif()
