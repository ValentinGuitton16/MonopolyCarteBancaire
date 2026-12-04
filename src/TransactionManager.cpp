#include "TransactionManager.h"
#include <LittleFS.h>

TransactionManager::TransactionManager() {}

void TransactionManager::begin() {
    loadProfiles();
    loadPlayers();
    loadTransactions();
}

bool TransactionManager::loadProfiles() {
    if (!LittleFS.exists("/profiles.json")) return false;
    File file = LittleFS.open("/profiles.json", "r");
    if (!file) return false;
    JsonDocument doc;
    if (deserializeJson(doc, file)) { file.close(); return false; }
    file.close();
    
    profiles.clear();
    JsonArray arr = doc.as<JsonArray>();
    for (JsonObject p : arr) {
        profiles.push_back({p["uid"].as<String>(), p["pseudo"].as<String>()});
    }
    return true;
}

bool TransactionManager::saveProfiles() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (const auto& p : profiles) {
        JsonObject obj = arr.add<JsonObject>();
        obj["uid"] = p.uid;
        obj["pseudo"] = p.pseudo;
    }
    File file = LittleFS.open("/profiles.json", "w");
    if (!file) return false;
    serializeJson(doc, file);
    file.close();
    return true;
}

String TransactionManager::getProfilePseudo(const String& uid) {
    for (auto& prof : profiles) {
        if (prof.uid == uid) return prof.pseudo;
    }
    return "";
}

bool TransactionManager::loadPlayers() {
    if (!LittleFS.exists("/players.json")) return false;
    File file = LittleFS.open("/players.json", "r");
    if (!file) return false;

    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, file);
    file.close();

    if (error) return false;

    players.clear();
    JsonArray arr = doc.as<JsonArray>();
    for (JsonObject p : arr) {
        Player player;
        player.uid = p["uid"].as<String>();
        player.pseudo = p["pseudo"].as<String>();
        player.balance = p["balance"].as<long>();
        player.role = p["role"].as<String>();
        players.push_back(player);
    }
    return true;
}

bool TransactionManager::savePlayers() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (const auto& p : players) {
        JsonObject obj = arr.add<JsonObject>();
        obj["uid"] = p.uid;
        obj["pseudo"] = p.pseudo;
        obj["balance"] = p.balance;
        obj["role"] = p.role;
    }

    File file = LittleFS.open("/players.json", "w");
    if (!file) return false;
    serializeJson(doc, file);
    file.close();
    return true;
}

Player* TransactionManager::getPlayerByUid(const String& uid) {
    for (auto& p : players) {
        if (p.uid == uid) return &p;
    }
    return nullptr;
}

bool TransactionManager::enrollPlayer(const String& uid, const String& pseudo, long initialBalance) {
    Player* existing = getPlayerByUid(uid);
    if (existing) {
        existing->pseudo = pseudo;
        existing->balance = initialBalance;
    } else {
        Player p = {uid, pseudo, initialBalance, "player"};
        players.push_back(p);
    }
    
    // Mettre à jour la base des profils
    bool profileExists = false;
    for (auto& prof : profiles) {
        if (prof.uid == uid) {
            prof.pseudo = pseudo;
            profileExists = true;
            break;
        }
    }
    if (!profileExists) profiles.push_back({uid, pseudo});
    saveProfiles();
    
    return savePlayers();
}

bool TransactionManager::removePlayer(const String& uid) {
    players.erase(std::remove_if(players.begin(), players.end(), [&](const Player& p){ return p.uid == uid; }), players.end());
    return savePlayers();
}

bool TransactionManager::updateBalance(const String& uid, long newBalance) {
    Player* p = getPlayerByUid(uid);
    if (!p) return false;
    p->balance = newBalance;
    return savePlayers();
}

bool TransactionManager::loadTransactions() {
    if (!LittleFS.exists("/transactions.json")) return false;
    File file = LittleFS.open("/transactions.json", "r");
    if (!file) return false;

    JsonDocument doc; // Permet de stocker de gros fichiers, sur ESP32 c'est alloué dynamiquement
    DeserializationError error = deserializeJson(doc, file);
    file.close();

    if (error) return false;

    transactions.clear();
    JsonArray arr = doc.as<JsonArray>();
    for (JsonObject t : arr) {
        Transaction tx;
        tx.id = t["id"].as<long>();
        tx.timestamp = t["timestamp"].as<long>();
        tx.fromUid = t["from"].as<String>();
        tx.toUid = t["to"].as<String>();
        tx.amount = t["amount"].as<long>();
        tx.motif = t["motif"].as<String>();
        transactions.push_back(tx);
        if (tx.id >= nextTxId) nextTxId = tx.id + 1;
    }
    return true;
}

bool TransactionManager::saveTransactions() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (const auto& tx : transactions) {
        JsonObject obj = arr.add<JsonObject>();
        obj["id"] = tx.id;
        obj["timestamp"] = tx.timestamp;
        obj["from"] = tx.fromUid;
        obj["to"] = tx.toUid;
        obj["amount"] = tx.amount;
        obj["motif"] = tx.motif;
    }

    File file = LittleFS.open("/transactions.json", "w");
    if (!file) return false;
    serializeJson(doc, file);
    file.close();
    return true;
}

bool TransactionManager::executeTransaction(const String& fromUid, const String& toUid, long amount, const String& motif) {
    if (amount <= 0 || fromUid == toUid) return false;
    
    Player* from = getPlayerByUid(fromUid);
    Player* to = getPlayerByUid(toUid);
    
    if (!from || !to) return false;
    
    // Si la source n'est pas la banque et qu'il n'y a pas assez d'argent, autoriser un solde négatif (dettes Monopoly) ou interdire ?
    // Dans le Monopoly classique, on peut s'endetter (hypothèques). On autorise le solde négatif.
    
    from->balance -= amount;
    to->balance += amount;
    
    savePlayers();
    
    Transaction tx;
    tx.id = nextTxId++;
    tx.timestamp = getSystemTime();
    tx.fromUid = fromUid;
    tx.toUid = toUid;
    tx.amount = amount;
    tx.motif = motif;
    
    transactions.push_back(tx);
    saveTransactions();
    
    return true;
}

bool TransactionManager::cancelLastTransaction() {
    if (transactions.empty()) return false;
    
    Transaction tx = transactions.back();
    
    // Rollback des balances
    Player* from = getPlayerByUid(tx.fromUid);
    Player* to = getPlayerByUid(tx.toUid);
    
    if (from) from->balance += tx.amount;
    if (to) to->balance -= tx.amount;
    savePlayers();
    
    transactions.pop_back();
    saveTransactions();
    
    // On peut aussi enregistrer une transaction inverse d'annulation, mais un pop est plus propre pour l'UI
    return true;
}

void TransactionManager::resetGame() {
    transactions.clear();
    saveTransactions();
    
    // Supprimer tous les joueurs sauf la banque
    std::vector<Player> newPlayers;
    for (const auto& p : players) {
        if (p.role == "bank") {
            Player bank = p;
            bank.balance = 15000000;
            newPlayers.push_back(bank);
        }
    }
    players = newPlayers;
    
    savePlayers();
    nextTxId = 1;
}

void TransactionManager::setSystemTime(long epochSeconds) {
    bootMillis = millis();
    timeOffset = epochSeconds;
}

long TransactionManager::getSystemTime() {
    if (timeOffset == 0) return millis() / 1000; // Si pas de sync, on utilise millis en secondes
    return timeOffset + ((millis() - bootMillis) / 1000);
}
