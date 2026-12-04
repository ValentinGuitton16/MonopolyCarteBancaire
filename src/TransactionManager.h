#pragma once
#include <Arduino.h>
#include <vector>
#include <ArduinoJson.h>

struct Player {
    String uid;
    String pseudo;
    long balance;
    String role;
};

struct Transaction {
    long id;
    long timestamp;
    String fromUid;
    String toUid;
    long amount;
    String motif;
};

enum class SystemState {
    IDLE,
    WAITING_CARD_TX,
    WAITING_CARD_ENROLL
};

struct PendingTx {
    String fromUid;
    String toUid;
    long amount;
    String motif;
};

struct Profile {
    String uid;
    String pseudo;
};

class TransactionManager {
public:
    TransactionManager();
    
    void begin();
    
    // Profils
    bool loadProfiles();
    bool saveProfiles();
    std::vector<Profile>& getProfiles() { return profiles; }
    String getProfilePseudo(const String& uid);

    // Joueurs
    bool loadPlayers();
    bool savePlayers();
    std::vector<Player>& getPlayers() { return players; }
    Player* getPlayerByUid(const String& uid);
    bool enrollPlayer(const String& uid, const String& pseudo, long initialBalance);
    bool removePlayer(const String& uid);
    bool updateBalance(const String& uid, long newBalance);
    
    // Transactions
    bool loadTransactions();
    bool saveTransactions();
    std::vector<Transaction>& getTransactions() { return transactions; }
    bool executeTransaction(const String& fromUid, const String& toUid, long amount, const String& motif);
    bool cancelLastTransaction();
    void resetGame();

    // Timestamp
    void setSystemTime(long epochSeconds);
    long getSystemTime();

private:
    std::vector<Player> players;
    std::vector<Transaction> transactions;
    std::vector<Profile> profiles;
    long nextTxId = 1;
    long timeOffset = 0; 
    unsigned long bootMillis = 0;
};
