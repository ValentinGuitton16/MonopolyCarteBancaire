#pragma once
#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include "TransactionManager.h"

extern SystemState currentState;
extern PendingTx pendingTx;
extern String pendingEnrollPseudo;
extern long pendingEnrollBalance;

class WebManager {
public:
    WebManager(TransactionManager* txMgr);
    void begin();
    void broadcastState();
    void broadcastToast(const String& message, const String& level);
    void askEnrollConfirmation(const String& uid, const String& oldPseudo, const String& newPseudo, long balance);

private:
    TransactionManager* txManager;
    AsyncWebServer server;
    AsyncWebSocket ws;
    
    void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t len);
    void handleWebSocketMessage(void* arg, uint8_t* data, size_t len, AsyncWebSocketClient* client);
};
