#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include "TransactionManager.h"
#include "RFIDManager.h"
#include "WebManager.h"

// Variables globales de l'état système (déclarées en extern dans WebManager.h)
SystemState currentState = SystemState::IDLE;
PendingTx pendingTx = {"", "", 0, ""};
String pendingEnrollPseudo = "";
long pendingEnrollBalance = 0;

TransactionManager txManager;
RFIDManager rfidManager;
WebManager webManager(&txManager);

const char* ssid = "MonopolyBank";
const char* password = ""; // Mettre un mot de passe si on le souhaite

void setup() {
    Serial.begin(115200);
    
    // Le paramètre "true" permet de formater LittleFS s'il échoue au montage (1ère utilisation)
    if (!LittleFS.begin(true)) {
        Serial.println("Erreur de montage LittleFS");
        return;
    }
    
    txManager.begin();
    rfidManager.begin();
    
    // Démarrage du point d'accès Wi-Fi
    WiFi.softAP(ssid, password);
    IPAddress IP = WiFi.softAPIP();
    Serial.print("Point d'accès démarré. IP: ");
    Serial.println(IP);
    
    webManager.begin();
    Serial.println("Serveur Web démarré");
}

void loop() {
    String uid = rfidManager.readCard();
    
    if (uid != "") {
        Serial.println("Carte lue : " + uid);
        
        if (currentState == SystemState::WAITING_CARD_TX) {
            // L'expéditeur est celui qui badge sa carte !
            if (uid == pendingTx.toUid) {
                webManager.broadcastToast("On ne peut pas se payer soi-même !", "warning");
            } else {
                pendingTx.fromUid = uid;
                if (txManager.executeTransaction(pendingTx.fromUid, pendingTx.toUid, pendingTx.amount, pendingTx.motif)) {
                    webManager.broadcastToast("Paiement validé !", "success");
                } else {
                    webManager.broadcastToast("Carte inconnue ou solde insuffisant.", "error");
                }
            }
            currentState = SystemState::IDLE;
            webManager.broadcastState();
            
        } else if (currentState == SystemState::WAITING_CARD_ENROLL) {
            Player* p = txManager.getPlayerByUid(uid);
            if (p != nullptr) {
                // Demander confirmation web
                webManager.askEnrollConfirmation(uid, p->pseudo, pendingEnrollPseudo, pendingEnrollBalance);
                currentState = SystemState::IDLE;
            } else {
                txManager.enrollPlayer(uid, pendingEnrollPseudo, pendingEnrollBalance);
                webManager.broadcastToast("Joueur " + pendingEnrollPseudo + " enregistré !", "success");
                currentState = SystemState::IDLE;
                webManager.broadcastState();
            }
            
        } else {
            // Lecture passive : affiche à qui appartient la carte pour infos
            Player* p = txManager.getPlayerByUid(uid);
            if (p) {
                webManager.broadcastToast("Lecteur : " + p->pseudo, "info");
            } else {
                webManager.broadcastToast("Carte non enregistrée (" + uid + ")", "warning");
            }
        }
    }
    
    delay(20); // Petite pause pour libérer le CPU
}
