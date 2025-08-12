cmake_minimum_required(VERSION 3.15)

include_directories(${CMAKE_SOURCE_DIR})
include(proj.conf)

find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})

# User
sdk_add_compile_definitions(-DCONFIG_CLI_CMD_ENABLE)
sdk_add_compile_definitions(-DBL_VERIFY)
sdk_add_include_directories(${CMAKE_SOURCE_DIR}/../../../../bsp/common/ES8388)
sdk_add_include_directories(${CMAKE_SOURCE_DIR}/include)

#sdk_add_compile_definitions(-DBL616_DHCP_DEBUG)

target_sources(app PRIVATE
                   wifi_manager/https/src/https.c
                   wifi_manager/https/src/bl_https.c
                   wifi_manager/wifi_task.c
                   wifi_manager/time_task.c
                   certs/siliconflow_cert.c
                   ui/lvgl_task.c
                   ui/main_ui.c
                   ui/chat_ui.c
                   ui/dict_ui.c
                   fatfs/fatfs_utils.c
                   audio/player/audio_play_task.c
                   audio/audio_init/audio_init.c
                   audio/capture/audio_capture_task.c
                   certs/siliconflow_cert.c
                   llm_client/message_task.c
                   ${CMAKE_SOURCE_DIR}/../../../../bsp/common/ES8388/bsp_es8388.c
                   nightlight/led_ws2812.c
                   nightlight/nightlight_ui.c
                   ui/fonts/sc_16_small.c
                   stt/baidu_stt_stream.c
                   tts/tts_task.c
                   clock/clock_ui.c
                   clock/alarm_ui.c
                   clock/stopwatch_ui.c
                   clock/countdown_ui.c
                   audio/audio_utils.c
                   clock/alarm_task.c
                   clock/alarm_edit_ui.c
                   ble/ble_hrm_client.c
                   ui/heart_rate_ui.c
                   )

sdk_add_include_directories(.)
sdk_add_include_directories(${CMAKE_SOURCE_DIR}/ble)
sdk_add_include_directories(${CMAKE_SOURCE_DIR}/wifi_manager/https/include)

sdk_set_main_file(main.c)

project(wifi_https)
