#ifndef SCHEDULING_MODULE_H
#define SCHEDULING_MODULE_H

#include <Arduino.h>
#include <EEPROM.h>
#include "deviceConfig.h"

struct ScheduleRecord {
  uint16_t id;
  uint8_t intervalHours;
  uint8_t durationType;
  uint8_t durationValue;
  uint8_t status;
  uint8_t reminderPending;
  uint8_t reserved;
  uint32_t startEpoch;
  uint32_t expirationEpoch;
  uint32_t nextReminderEpoch;
  uint32_t pendingEpoch;
  uint8_t usesStartTime;
  uint8_t startHour;
  uint8_t dispenseInProgress;
  uint8_t reserved2;
  uint32_t lastCompletedEpoch;
};

class Schedule {
 public:
  static constexpr uint8_t kMaxSchedules = 12;

  void begin();
  void loop();

  bool current(ScheduleRecord &record) const;
  bool currentTime(uint32_t &epoch) const;
  bool isAcknowledged(uint16_t id) const;
  bool acknowledgeCurrent();
  void completeCurrent(uint16_t id, bool successful);
  bool markDispensingStarted(uint16_t id);

  bool createSchedule(TimeSchedule interval, DurationType durationType,
                      uint8_t durationValue, uint16_t &createdId);
  bool createProductionSchedule(TimeSchedule interval, uint8_t durationDays,
                                uint8_t startHour, uint16_t &createdId);
  bool deleteScheduleAt(uint8_t index);
  uint8_t scheduleCount() const;
  bool scheduleAt(uint8_t index, ScheduleRecord &record) const;

  bool setTestMode(bool testMode);
  bool isTestMode() const { return database_.mode != 0; }
  uint32_t intervalSeconds(TimeSchedule interval) const;

  static const char *scheduleName(TimeSchedule interval);
  static const char *durationName(DurationType type);

 private:
  static constexpr uint32_t kDatabaseMagic = 0x50494C4CUL;
  static constexpr uint8_t kDatabaseVersion = 2;
  static constexpr int kEepromAddress = 64;

  struct Database {
    uint32_t magic;
    uint8_t version;
    uint8_t mode;
    uint8_t count;
    uint8_t reserved;
    uint16_t nextId;
    uint32_t generation;
    ScheduleRecord records[kMaxSchedules];
    uint16_t checksum;
  };

  Database database_{};
  uint8_t activeEepromBank_ = 0;
  bool rtcReady_ = false;
  bool rtcStarted_ = false;
  bool hasPolledRtc_ = false;
  uint32_t lastRtcPoll_ = 0;
  uint32_t currentEpoch_ = 0;
  uint16_t acknowledgedId_ = 0;
  bool bootRecoveryPending_ = true;

  bool readRtc(uint32_t &epoch) const;
  void loadDatabase();
  void saveDatabase();
  uint16_t checksum(const Database &db) const;
  bool validDatabase(const Database &db) const;
  void removeAt(uint8_t index);
  bool validateDuration(DurationType type, uint8_t value) const;
  bool addSchedule(TimeSchedule interval, DurationType durationType,
                   uint8_t durationValue, uint8_t startHour,
                   bool usesStartTime, uint16_t &createdId);
  bool validInterval(TimeSchedule interval) const;
  uint32_t expirationFrom(uint32_t startEpoch, DurationType type,
                          uint8_t value) const;
  uint32_t calendarDayExpiration(uint32_t creationEpoch, uint8_t days) const;
  uint32_t firstScheduledEpoch(const ScheduleRecord &record, uint32_t now,
                               bool strictlyAfter) const;
  void recoverAfterRestart(uint32_t now);
  void processSchedules(uint32_t now);
};

#endif
