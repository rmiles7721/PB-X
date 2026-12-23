# MQTT-C (MIT, https://github.com/LiamBindle/MQTT-C) - pbxd's MQTT client (task 19).
# mqtt_pal.c isn't used: pbxmqtt.cpp has the socket functions (plain or TLS).
add_library(mqttc STATIC mqtt.c)
target_include_directories(mqttc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(mqttc PUBLIC MQTT_USE_CUSTOM_SOCKET_HANDLE)
if(MSVC)
  target_compile_options(mqttc PUBLIC /FIpbx_mqtt_sock.h)
else()
  target_compile_options(mqttc PUBLIC -include ${CMAKE_CURRENT_SOURCE_DIR}/pbx_mqtt_sock.h)
  target_compile_options(mqttc PRIVATE -w)
endif()
if(WIN32)
  target_link_libraries(mqttc PUBLIC ws2_32)
endif()
