#include "WebManager.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

WebManager::WebManager(TransactionManager* txMgr) : txManager(txMgr), server(80), ws("/ws") {}

void WebManager::begin() {
    // Fichiers statiques
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
        request->send(LittleFS, "/index.html", "text/html");
    });
    server.on("/style.css", HTTP_GET, [](AsyncWebServerRequest *request){
        request->send(LittleFS, "/style.css", "text/css");
    });
    server.on("/app.js", HTTP_GET, [](AsyncWebServerRequest *request){
        request->send(LittleFS, "/app.js", "text/javascript");
    });

    ws.onEvent([this](AsyncWebSocket* s, AsyncWebSocketClient* c, AwsEventType type, void* arg, uint8_t* data, size_t len) {
        onWsEvent(s, c, type, arg, data, len);
    });
    server.addHandler(&ws);
    server.begin();
}

void WebManager::onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) {
        broadcastState(); // Envoie l'état au client qui vient de se connecter
    } else if (type == WS_EVT_DATA) {
        handleWebSocketMessage(arg, data, len, client);
    }
}

void WebManager::handleWebSocketMessage(void* arg, uint8_t* data, size_t len, AsyncWebSocketClient* client) {
    AwsFrameInfo* info = (AwsFrameInfo*)arg;
    if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        data[len] = 0;
        String msg = (char*)data;
        
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, msg);
        if (error) return;

        String action = doc["action"].as<String>();

        if (action == "sync_time") {
            long epoch = doc["timestamp"].as<long>();
            txManager->setSystemTime(epoch);
            
        } else if (action == "prepare_tx") {
            pendingTx.fromUid = doc["from"].as<String>();
            pendingTx.toUid = doc["to"].as<String>();
            pendingTx.amount = doc["amount"].as<long>();
            pendingTx.motif = doc["motif"].as<String>();
            
            // Si l'expéditeur est la banque, on exécute tout de suite sans carte
            if (pendingTx.fromUid == "00000000") {
                txManager->executeTransaction(pendingTx.fromUid, pendingTx.toUid, pendingTx.amount, pendingTx.motif);
                broadcastToast("Virement de la banque effectué", "success");
                currentState = SystemState::IDLE;
                broadcastState();
            } else {
                currentState = SystemState::WAITING_CARD_TX;
                broadcastState(); // Notifier tout le monde de l'attente
            }
            
        } else if (action == "cancel_tx_wait") {
            currentState = SystemState::IDLE;
            broadcastState();
            broadcastToast("En attente annulée", "info");
            
        } else if (action == "prepare_enroll") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            pendingEnrollPseudo = doc["pseudo"].as<String>();
            pendingEnrollBalance = doc["balance"].as<long>();
            currentState = SystemState::WAITING_CARD_ENROLL;
            broadcastState();
            
        } else if (action == "confirm_enroll_yes") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            txManager->enrollPlayer(doc["uid"].as<String>(), doc["pseudo"].as<String>(), doc["balance"].as<long>());
            broadcastToast("Joueur " + doc["pseudo"].as<String>() + " enregistré !", "success");
            currentState = SystemState::IDLE;
            broadcastState();
            
        } else if (action == "add_known_player") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            String uid = doc["uid"].as<String>();
            long balance = doc["balance"].as<long>();
            String pseudo = txManager->getProfilePseudo(uid);
            if (pseudo != "") {
                txManager->enrollPlayer(uid, pseudo, balance);
                broadcastToast("Joueur " + pseudo + " ajouté !", "success");
                broadcastState();
            } else {
                broadcastToast("Profil introuvable", "error");
            }
            
        } else if (action == "remove_player") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            txManager->removePlayer(doc["uid"].as<String>());
            broadcastState();
            broadcastToast("Joueur retiré", "success");
            
        } else if (action == "admin_set_balance") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            txManager->updateBalance(doc["uid"].as<String>(), doc["amount"].as<long>());
            broadcastState();
            broadcastToast("Solde mis à jour", "success");
            
        } else if (action == "admin_reset") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            txManager->resetGame();
            broadcastState();
            broadcastToast("Partie réinitialisée", "success");
            
        } else if (action == "admin_cancel_last_tx") {
            if (doc["pin"].as<String>() != "1234") {
                broadcastToast("Code PIN incorrect", "error");
                return;
            }
            if (txManager->cancelLastTransaction()) {
                broadcastState();
                broadcastToast("Dernière transaction annulée", "success");
            } else {
                broadcastToast("Rien à annuler", "error");
            }
        }
    }
}

void WebManager::broadcastState() {
    JsonDocument doc;
    doc["type"] = "state";
    
    // État courant (pour savoir si on attend une carte)
    if (currentState == SystemState::IDLE) doc["sysState"] = "IDLE";
    else if (currentState == SystemState::WAITING_CARD_TX) doc["sysState"] = "WAITING_CARD_TX";
    else if (currentState == SystemState::WAITING_CARD_ENROLL) doc["sysState"] = "WAITING_CARD_ENROLL";
    
    if (currentState == SystemState::WAITING_CARD_TX) {
        doc["pendingTxFrom"] = pendingTx.fromUid;
    }

    JsonArray profArr = doc["profiles"].to<JsonArray>();
    for (const auto& prof : txManager->getProfiles()) {
        JsonObject obj = profArr.add<JsonObject>();
        obj["uid"] = prof.uid;
        obj["pseudo"] = prof.pseudo;
    }

    JsonArray playersArr = doc["players"].to<JsonArray>();
    for (const auto& p : txManager->getPlayers()) {
        JsonObject obj = playersArr.add<JsonObject>();
        obj["uid"] = p.uid;
        obj["pseudo"] = p.pseudo;
        obj["balance"] = p.balance;
        obj["role"] = p.role;
    }

    JsonArray txArr = doc["transactions"].to<JsonArray>();
    for (const auto& tx : txManager->getTransactions()) {
        JsonObject obj = txArr.add<JsonObject>();
        obj["id"] = tx.id;
        obj["timestamp"] = tx.timestamp;
        obj["from"] = tx.fromUid;
        obj["to"] = tx.toUid;
        obj["amount"] = tx.amount;
        obj["motif"] = tx.motif;
    }

    String output;
    serializeJson(doc, output);
    ws.textAll(output);
}

void WebManager::askEnrollConfirmation(const String& uid, const String& oldPseudo, const String& newPseudo, long balance) {
    JsonDocument doc;
    doc["type"] = "confirm_enroll";
    doc["uid"] = uid;
    doc["old_pseudo"] = oldPseudo;
    doc["new_pseudo"] = newPseudo;
    doc["balance"] = balance;
    
    String output;
    serializeJson(doc, output);
    ws.textAll(output);
}

void WebManager::broadcastToast(const String& message, const String& level) {
    JsonDocument doc;
    doc["type"] = "toast";
    doc["message"] = message;
    doc["level"] = level; // "success", "error", "info"
    
    String output;
    serializeJson(doc, output);
    ws.textAll(output);
}
