/*
 * pbxmqtt.hpp - PB-X: MQTT client in pbxd (task 19)
 *
 * Publishes the BBS's state with Home Assistant discovery (the same
 * entities the Mystic bridge bbsmqtt.py sends) and runs actions when
 * subscribed topics change (as bbsmqttd.py: flag / file / run).
 * Settings: PBX.INI [MQTT] and [MQTT Sub 1] .. [MQTT Sub 8].
 */
#pragma once
#include <string>
#include <vector>
#include <ctime>

struct MqttNode
{
   int         num = 0;
   bool        busy = false;
   std::string user, action, location, service, peer;
   time_t      since = 0;
};

struct MqttWeb
{
   bool on = false;          /* WebSocket server listening */
   int  callers = 0;         /* WebSocket callers on now */
   int  certDays = -1;       /* -1: no certificate */
};

/* (re)read the settings; sysDir / dataDir end in a slash */
void mqtt_configure(const std::string& sysDir, const std::string& dataDir);
/* the settings are other ones now: disconnect, read them, connect again (mqtt_tick does it) */
void mqtt_change();
/* call often from pbxd's main loop */
void mqtt_tick(const std::vector<MqttNode>& nodes, const MqttWeb& web);
/* pbxd is ending: "Offline", disconnect */
void mqtt_shutdown();
/* log lines for pbxd's log */
std::vector<std::string> mqtt_take_log();
