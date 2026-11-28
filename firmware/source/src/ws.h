#pragma once
// Live status over a WebSocket: ws://<rover>:81/ws?token=<token>
// Tokens come from GET /api/ws-token (read level) and work once, within 60 s.
#include <Arduino.h>
String wsNewToken();
