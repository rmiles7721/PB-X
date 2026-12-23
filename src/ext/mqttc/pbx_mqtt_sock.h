/* PB-X: MQTT-C's socket handle is PB-X's own (plain socket or TLS through
   Mbed TLS); mqtt_pal_sendall / mqtt_pal_recvall are in src/node/pbxmqtt.cpp.
   Included by mqtt_pal.h through MQTT_USE_CUSTOM_SOCKET_HANDLE (CMake). */
#ifndef PBX_MQTT_SOCK_H
#define PBX_MQTT_SOCK_H
struct pbx_mqtt_sock;
typedef struct pbx_mqtt_sock *mqtt_pal_socket_handle;
#endif
