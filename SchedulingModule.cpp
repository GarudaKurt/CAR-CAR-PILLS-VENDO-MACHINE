#include "SchedulingModule.h"
#include "RTClib.h"
#include <Wire.h>
#include <stddef.h>
#include <string.h>

namespace {
constexpr uint8_t kStatusActive = 1;
constexpr uint8_t kStatusExpired = 2;
constexpr uint8_t kLegacyDatabaseVersion = 1;

struct LegacyScheduleRecordV1 {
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
};

struct LegacyDatabaseV1 {
  uint32_t magic;
  uint8_t version;
  uint8_t mode;
  uint8_t count;
  uint8_t reserved;
  uint16_t nextId;
  LegacyScheduleRecordV1 records[12];
  uint16_t checksum;
};

uint16_t checksumBytes(const uint8_t *bytes, size_t length) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < length; ++i) {
    crc ^= (uint16_t)bytes[i] << 8;
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
  }
  return crc;
}

bool leapYear(uint16_t year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

uint8_t daysInMonth(uint16_t year, uint8_t month) {
  static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && leapYear(year)) return 29;
  return days[month - 1];
}

uint32_t toEpoch(uint16_t year, uint8_t month, uint8_t day,
                 uint8_t hour, uint8_t minute, uint8_t second) {
  uint32_t days = 0;
  for (uint16_t y = 2000; y < year; ++y) days += leapYear(y) ? 366UL : 365UL;
  for (uint8_t m = 1; m < month; ++m) days += daysInMonth(year, m);
  days += day - 1;
  return days * 86400UL + hour * 3600UL + minute * 60UL + second;
}

uint32_t midnightEpoch(uint32_t epoch) {
  return epoch - (epoch % 86400UL);
}

void fromEpoch(uint32_t epoch, uint16_t &year, uint8_t &month, uint8_t &day,
               uint8_t &hour, uint8_t &minute, uint8_t &second) {
  uint32_t days = epoch / 86400UL;
  const uint32_t daySeconds = epoch % 86400UL;
  year = 2000;
  while (days >= (leapYear(year) ? 366UL : 365UL)) {
    days -= leapYear(year) ? 366UL : 365UL;
    ++year;
  }
  month = 1;
  while (days >= daysInMonth(year, month)) {
    days -= daysInMonth(year, month);
    ++month;
  }
  day = days + 1;
  hour = daySeconds / 3600UL;
  minute = (daySeconds % 3600UL) / 60UL;
  second = daySeconds % 60UL;
}

void printDateTime(uint32_t epoch) {
  uint16_t year;
  uint8_t month, day, hour, minute, second;
  fromEpoch(epoch, year, month, day, hour, minute, second);
  Serial.print(year); Serial.print('-');
  if (month < 10) Serial.print('0'); Serial.print(month); Serial.print('-');
  if (day < 10) Serial.print('0'); Serial.print(day); Serial.print(' ');
  if (hour < 10) Serial.print('0'); Serial.print(hour); Serial.print(':');
  if (minute < 10) Serial.print('0'); Serial.print(minute); Serial.print(':');
  if (second < 10) Serial.print('0'); Serial.print(second);
}
}

RTC_DS3231 rtc;

const char *Schedule::scheduleName(TimeSchedule interval) {
  switch (interval) {
    case TimeSchedule::EveryFourHr: return "Every 4 Hours";
    case TimeSchedule::EverySixHr: return "Every 6 Hours";
    case TimeSchedule::EveryEightHr: return "Every 8 Hours";
    case TimeSchedule::EveryTwelveHr: return "Every 12 Hours";
  }
  return "Invalid interval";
}

const char *Schedule::durationName(DurationType type) {
  switch (type) {
    case DurationType::Days: return "Days";
    case DurationType::Weeks: return "Weeks";
    case DurationType::Months: return "Months";
  }
  return "Unknown";
}

uint32_t Schedule::intervalSeconds(TimeSchedule interval) const {
  const uint8_t hours = (uint8_t)interval;
  if (database_.mode) {
    // Preserve the established 4h=5min and 8h=8min mappings. Keep 6h
    // and 12h test intervals distinct from those schedules.
    switch (interval) {
      case TimeSchedule::EveryFourHr: return 300UL;
      case TimeSchedule::EverySixHr: return 360UL;
      case TimeSchedule::EveryEightHr: return 480UL;
      case TimeSchedule::EveryTwelveHr: return 600UL;
    }
  } else {
    return (uint32_t)hours * 3600UL;
  }
  return 0;
}

uint16_t Schedule::checksum(const Database &db) const {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&db);
  return checksumBytes(bytes, offsetof(Database, checksum));
}

void Schedule::saveDatabase() {
  database_.magic = kDatabaseMagic;
  database_.version = kDatabaseVersion;
  ++database_.generation;
  database_.checksum = checksum(database_);
  const uint8_t targetBank = activeEepromBank_ == 0 ? 1 : 0;
  const int targetAddress = kEepromAddress +
      (int)targetBank * (int)sizeof(Database);
  EEPROM.put(targetAddress, database_);
  activeEepromBank_ = targetBank;
}

bool Schedule::validInterval(TimeSchedule interval) const {
  return interval == TimeSchedule::EveryFourHr ||
         interval == TimeSchedule::EverySixHr ||
         interval == TimeSchedule::EveryEightHr ||
         interval == TimeSchedule::EveryTwelveHr;
}

bool Schedule::validateDuration(DurationType type, uint8_t value) const {
  switch (type) {
    case DurationType::Days: return value == 1 || value == 3 || value == 5;
    case DurationType::Weeks: return value == 1 || value == 2 || value == 3;
    case DurationType::Months: return value == 1 || value == 6 || value == 12;
  }
  return false;
}

bool Schedule::validDatabase(const Database &candidate) const {
  if (candidate.magic != kDatabaseMagic ||
      candidate.version != kDatabaseVersion || candidate.mode > 1 ||
      candidate.count > kMaxSchedules || candidate.nextId == 0 ||
      candidate.checksum != checksum(candidate)) return false;

  for (uint8_t i = 0; i < candidate.count; ++i) {
    const ScheduleRecord &record = candidate.records[i];
    const bool validStoredDuration = record.usesStartTime
        ? record.durationType == (uint8_t)DurationType::Days &&
          record.durationValue >= 1 && record.durationValue <= 30 &&
          record.startHour < 24
        : validateDuration((DurationType)record.durationType, record.durationValue);
    if (record.id == 0 || !validInterval((TimeSchedule)record.intervalHours) ||
        record.usesStartTime > 1 || record.dispenseInProgress > 1 ||
        record.reminderPending > 1 || !validStoredDuration ||
        record.status != kStatusActive || record.startEpoch >= record.expirationEpoch ||
        record.nextReminderEpoch < record.startEpoch) return false;
  }
  return true;
}

void Schedule::loadDatabase() {
  Database bank0{};
  Database bank1{};
  EEPROM.get(kEepromAddress, bank0);
  EEPROM.get(kEepromAddress + (int)sizeof(Database), bank1);
  const bool bank0Valid = validDatabase(bank0);
  const bool bank1Valid = validDatabase(bank1);
  if (bank0Valid || bank1Valid) {
    if (bank0Valid && bank1Valid) {
      activeEepromBank_ = (int32_t)(bank1.generation - bank0.generation) > 0 ? 1 : 0;
    } else {
      activeEepromBank_ = bank1Valid ? 1 : 0;
    }
    database_ = activeEepromBank_ == 0 ? bank0 : bank1;
    Serial.print(F("Loaded EEPROM schedule bank "));
    Serial.print(activeEepromBank_);
    Serial.print(F(" generation "));
    Serial.println(database_.generation);
    return;
  }

  struct Header { uint32_t magic; uint8_t version; } header;
  EEPROM.get(kEepromAddress, header);
  if (header.magic == kDatabaseMagic && header.version == kLegacyDatabaseVersion) {
    LegacyDatabaseV1 legacy;
    EEPROM.get(kEepromAddress, legacy);
    bool legacyValid = legacy.magic == kDatabaseMagic &&
                       legacy.version == kLegacyDatabaseVersion &&
                       legacy.mode <= 1 && legacy.count <= kMaxSchedules &&
                       legacy.nextId != 0 &&
                       legacy.checksum == checksumBytes(
                           reinterpret_cast<const uint8_t *>(&legacy),
                           offsetof(LegacyDatabaseV1, checksum));
    if (legacyValid) {
      for (uint8_t i = 0; i < legacy.count; ++i) {
        const LegacyScheduleRecordV1 &oldRecord = legacy.records[i];
        if (oldRecord.id == 0 ||
            !validInterval((TimeSchedule)oldRecord.intervalHours) ||
            !validateDuration((DurationType)oldRecord.durationType,
                              oldRecord.durationValue) ||
            oldRecord.status != kStatusActive ||
            oldRecord.startEpoch >= oldRecord.expirationEpoch ||
            oldRecord.nextReminderEpoch < oldRecord.startEpoch) {
          legacyValid = false;
          break;
        }
      }
    }

    if (legacyValid) {
      memset(&database_, 0, sizeof(database_));
      database_.magic = kDatabaseMagic;
      database_.version = kDatabaseVersion;
      database_.mode = legacy.mode;
      database_.count = legacy.count;
      database_.reserved = legacy.reserved;
      database_.nextId = legacy.nextId;
      database_.generation = 0;
      for (uint8_t i = 0; i < legacy.count; ++i) {
        const LegacyScheduleRecordV1 &oldRecord = legacy.records[i];
        ScheduleRecord &record = database_.records[i];
        record.id = oldRecord.id;
        record.intervalHours = oldRecord.intervalHours;
        record.durationType = oldRecord.durationType;
        record.durationValue = oldRecord.durationValue;
        record.status = oldRecord.status;
        record.reminderPending = oldRecord.reminderPending;
        record.reserved = oldRecord.reserved;
        record.startEpoch = oldRecord.startEpoch;
        record.expirationEpoch = oldRecord.expirationEpoch;
        record.nextReminderEpoch = oldRecord.nextReminderEpoch;
        record.pendingEpoch = oldRecord.pendingEpoch;
        record.usesStartTime = 0;
        record.startHour = 0;
        record.dispenseInProgress = 0;
        record.reserved2 = 0;
        record.lastCompletedEpoch = 0;
      }
      activeEepromBank_ = 0;
      saveDatabase();
      Serial.println(F("EEPROM schedules migrated from version 1 to version 2."));
      return;
    }
    Serial.println(F("ERROR: legacy EEPROM schedule data is invalid; loading defaults."));
  }

  memset(&database_, 0, sizeof(database_));
  database_.mode = TEST_MODE ? 1 : 0;
  database_.nextId = 1;
  activeEepromBank_ = 0;
  saveDatabase();
  Serial.println(F("EEPROM schedule data invalid or uninitialized; defaults loaded."));
}

bool Schedule::readRtc(uint32_t &epoch) const {
  if (!rtcStarted_ || rtc.lostPower()) return false;
  const DateTime now = rtc.now();
  if (!now.isValid()) return false;
  epoch = now.secondstime(); // RTClib seconds since 2000-01-01
  return true;
}

uint32_t Schedule::expirationFrom(uint32_t startEpoch, DurationType type,
                                  uint8_t value) const {
  if (type == DurationType::Days) return startEpoch + (uint32_t)value * 86400UL;
  if (type == DurationType::Weeks) return startEpoch + (uint32_t)value * 7UL * 86400UL;

  uint16_t year;
  uint8_t month, day, hour, minute, second;
  fromEpoch(startEpoch, year, month, day, hour, minute, second);
  uint16_t totalMonth = year * 12U + (month - 1) + value;
  year = totalMonth / 12U;
  month = (totalMonth % 12U) + 1;
  const uint8_t lastDay = daysInMonth(year, month);
  if (day > lastDay) day = lastDay;
  return toEpoch(year, month, day, hour, minute, second);
}

uint32_t Schedule::calendarDayExpiration(uint32_t creationEpoch, uint8_t days) const {
  return midnightEpoch(creationEpoch) + (uint32_t)days * 86400UL;
}

uint32_t Schedule::firstScheduledEpoch(const ScheduleRecord &record, uint32_t now,
                                      bool strictlyAfter) const {
  const uint32_t interval = (uint32_t)record.intervalHours * 3600UL;
  const uint32_t anchor = midnightEpoch(record.startEpoch) +
                          (uint32_t)record.startHour * 3600UL;
  if (now < anchor) return anchor;

  const uint32_t elapsed = now - anchor;
  uint32_t steps = elapsed / interval;
  if ((elapsed % interval) != 0 || strictlyAfter) ++steps;
  return anchor + steps * interval;
}

void Schedule::begin() {
  Wire.begin();
  rtcStarted_ = rtc.begin();
  if (!rtcStarted_) Serial.println(F("ERROR: DS3231 not found; RTC scheduling unavailable."));
  else if (rtc.lostPower()) Serial.println(F("ERROR: DS3231 lost power; set its clock before scheduling."));
  loadDatabase();
  Serial.print(F("Medication scheduler ready; mode="));
  Serial.println(isTestMode() ? F("TEST") : F("PRODUCTION"));
  Serial.print(F("Active EEPROM schedules: "));
  Serial.println(database_.count);
}

bool Schedule::createSchedule(TimeSchedule interval, DurationType durationType,
                              uint8_t durationValue, uint16_t &createdId) {
  return addSchedule(interval, durationType, durationValue, 0, false, createdId);
}

bool Schedule::createProductionSchedule(TimeSchedule interval, uint8_t durationDays,
                                        uint8_t startHour, uint16_t &createdId) {
  return addSchedule(interval, DurationType::Days, durationDays, startHour, true,
                     createdId);
}

bool Schedule::addSchedule(TimeSchedule interval, DurationType durationType,
                           uint8_t durationValue, uint8_t startHour,
                           bool usesStartTime, uint16_t &createdId) {
  const bool validDuration = usesStartTime
      ? durationType == DurationType::Days && durationValue >= 1 &&
        durationValue <= 30 && startHour < 24
      : validateDuration(durationType, durationValue);
  if (!validInterval(interval) || !validDuration || database_.count >= kMaxSchedules)
    return false;
  uint32_t now;
  if (!readRtc(now)) {
    Serial.println(F("ERROR: schedule not saved; DS3231 time is invalid."));
    return false;
  }

  ScheduleRecord pendingRecord{};
  pendingRecord.intervalHours = (uint8_t)interval;
  pendingRecord.startEpoch = now;
  pendingRecord.startHour = startHour;
  const uint32_t firstReminder = usesStartTime
      ? firstScheduledEpoch(pendingRecord, now, false)
      : now + intervalSeconds(interval);
  const uint32_t expiration = usesStartTime
      ? calendarDayExpiration(now, durationValue)
      : expirationFrom(now, durationType, durationValue);
  if (firstReminder >= expiration) {
    Serial.println(F("ERROR: no scheduled dispensing time remains before expiration."));
    return false;
  }

  ScheduleRecord &record = database_.records[database_.count++];
  memset(&record, 0, sizeof(record));
  uint16_t candidateId = database_.nextId ? database_.nextId : 1;
  bool idInUse;
  do {
    idInUse = false;
    for (uint8_t i = 0; i + 1 < database_.count; ++i) {
      if (database_.records[i].id == candidateId) {
        idInUse = true;
        ++candidateId;
        if (candidateId == 0) candidateId = 1;
        break;
      }
    }
  } while (idInUse);
  record.id = candidateId;
  database_.nextId = candidateId + 1;
  if (database_.nextId == 0) database_.nextId = 1;
  record.intervalHours = (uint8_t)interval;
  record.durationType = (uint8_t)durationType;
  record.durationValue = durationValue;
  record.status = kStatusActive;
  record.startEpoch = now;
  record.expirationEpoch = expiration;
  record.usesStartTime = usesStartTime ? 1 : 0;
  record.startHour = startHour;
  record.dispenseInProgress = 0;
  record.lastCompletedEpoch = 0;
  record.nextReminderEpoch = firstReminder;
  createdId = record.id;
  saveDatabase();

  Serial.print(F("Saved schedule #")); Serial.print(createdId);
  Serial.print(F(" ")); Serial.print(scheduleName(interval));
  Serial.print(F(" for ")); Serial.print(durationValue);
  Serial.print(' '); Serial.print(durationName(durationType));
  if (usesStartTime) {
    Serial.print(F("; selected daily start "));
    if (startHour < 10) Serial.print('0'); Serial.print(startHour);
    Serial.print(F(":00"));
  }
  Serial.print(F("; starts ")); printDateTime(record.startEpoch);
  Serial.print(F("; next dose ")); printDateTime(record.nextReminderEpoch);
  Serial.print(F("; expires ")); printDateTime(record.expirationEpoch);
  Serial.println();
  return true;
}

void Schedule::removeAt(uint8_t index) {
  if (index >= database_.count) return;
  if (acknowledgedId_ == database_.records[index].id) acknowledgedId_ = 0;
  for (uint8_t i = index; i + 1 < database_.count; ++i)
    database_.records[i] = database_.records[i + 1];
  --database_.count;
  memset(&database_.records[database_.count], 0, sizeof(ScheduleRecord));
}

bool Schedule::deleteScheduleAt(uint8_t index) {
  if (index >= database_.count) return false;
  const uint16_t deletedId = database_.records[index].id;
  removeAt(index);
  saveDatabase();
  Serial.print(F("Deleted schedule #")); Serial.println(deletedId);
  return true;
}

uint8_t Schedule::scheduleCount() const { return database_.count; }

bool Schedule::scheduleAt(uint8_t index, ScheduleRecord &record) const {
  if (index >= database_.count) return false;
  record = database_.records[index];
  return true;
}

bool Schedule::current(ScheduleRecord &record) const {
  int8_t found = -1;
  for (uint8_t i = 0; i < database_.count; ++i) {
    const ScheduleRecord &candidate = database_.records[i];
    if (candidate.status != kStatusActive || !candidate.reminderPending) continue;
    if (found < 0 || candidate.pendingEpoch < database_.records[found].pendingEpoch)
      found = i;
  }
  if (found < 0) return false;
  record = database_.records[found];
  return true;
}

bool Schedule::acknowledgeCurrent() {
  ScheduleRecord record;
  if (!current(record)) return false;
  acknowledgedId_ = record.id;
  Serial.print(F("Personnel acknowledged schedule #")); Serial.println(record.id);
  return true;
}

bool Schedule::isAcknowledged(uint16_t id) const {
  return id != 0 && acknowledgedId_ == id;
}

bool Schedule::markDispensingStarted(uint16_t id) {
  for (uint8_t i = 0; i < database_.count; ++i) {
    ScheduleRecord &record = database_.records[i];
    if (record.id == id && record.reminderPending && !record.dispenseInProgress) {
      record.dispenseInProgress = 1;
      saveDatabase();
      Serial.print(F("Dispensing start persisted for schedule #"));
      Serial.println(id);
      return true;
    }
  }
  Serial.print(F("ERROR: refusing duplicate or invalid dispense start for schedule #"));
  Serial.println(id);
  return false;
}

void Schedule::completeCurrent(uint16_t id, bool successful) {
  for (uint8_t i = 0; i < database_.count; ++i) {
    ScheduleRecord &record = database_.records[i];
    if (record.id == id) {
      if (successful) {
        uint32_t completedAt = currentEpoch_;
        if (readRtc(completedAt)) record.lastCompletedEpoch = completedAt;
        else record.lastCompletedEpoch = currentEpoch_;
      }
      record.reminderPending = 0;
      record.pendingEpoch = 0;
      record.dispenseInProgress = 0;
      acknowledgedId_ = 0;
      saveDatabase();
      Serial.print(successful ? F("Dispensing completed for schedule #")
                              : F("Dispensing request ended without success for schedule #"));
      Serial.println(id);
      return;
    }
  }
}

bool Schedule::currentTime(uint32_t &epoch) const {
  if (!rtcReady_) return false;
  epoch = currentEpoch_;
  return true;
}

bool Schedule::setTestMode(bool testMode) {
  const uint8_t requested = testMode ? 1 : 0;
  if (database_.mode == requested) return true;
  if (acknowledgedId_ != 0) {
    Serial.println(F("Mode change ignored while dispensing."));
    return false;
  }
  for (uint8_t i = 0; i < database_.count; ++i) {
    if (database_.records[i].reminderPending) {
      Serial.println(F("Mode change ignored while a reminder is pending."));
      return false;
    }
  }
  uint32_t now;
  if (!readRtc(now)) {
    Serial.println(F("ERROR: mode not changed; DS3231 time is invalid."));
    return false;
  }
  database_.mode = requested;
  for (uint8_t i = 0; i < database_.count; ++i) {
    ScheduleRecord &record = database_.records[i];
    if (record.usesStartTime && !testMode) {
      record.nextReminderEpoch = firstScheduledEpoch(record, now, true);
    } else {
      record.nextReminderEpoch = now +
          intervalSeconds((TimeSchedule)record.intervalHours);
    }
  }
  saveDatabase();
  Serial.print(F("Operating mode changed to "));
  Serial.println(testMode ? F("TEST") : F("PRODUCTION"));
  return true;
}

void Schedule::recoverAfterRestart(uint32_t now) {
  bool changed = false;
  for (uint8_t i = 0; i < database_.count; ++i) {
    ScheduleRecord &record = database_.records[i];
    if (record.dispenseInProgress) {
      Serial.print(F("Interrupted dispensing found after restart; skipping this dose for schedule #"));
      Serial.println(record.id);
      record.dispenseInProgress = 0;
      record.reminderPending = 0;
      record.pendingEpoch = 0;
      changed = true;
    }

    if (!record.reminderPending && record.nextReminderEpoch <= now) {
      if (record.usesStartTime && !database_.mode) {
        record.nextReminderEpoch = firstScheduledEpoch(record, now, true);
      } else {
        const uint32_t interval = intervalSeconds(
            (TimeSchedule)record.intervalHours);
        const uint32_t lateBy = now - record.nextReminderEpoch;
        const uint32_t skipped = lateBy / interval + 1;
        record.nextReminderEpoch += skipped * interval;
      }
      Serial.print(F("Missed dose during restart skipped for schedule #"));
      Serial.println(record.id);
      changed = true;
    }
  }
  if (changed) saveDatabase();
}

void Schedule::processSchedules(uint32_t now) {
  bool changed = false;
  uint8_t index = 0;
  while (index < database_.count) {
    ScheduleRecord &record = database_.records[index];
    if (now >= record.expirationEpoch) {
      if (record.id == acknowledgedId_) {
        // Finish a dispense already acknowledged before expiring its record.
        ++index;
        continue;
      }
      record.status = kStatusExpired;
      Serial.print(F("Schedule expired and removed from EEPROM: #"));
      Serial.println(record.id);
      removeAt(index);
      changed = true;
      continue;
    }

    if (record.dispenseInProgress) {
      ++index;
      continue;
    }

    const uint32_t interval = intervalSeconds((TimeSchedule)record.intervalHours);
    if (record.reminderPending) {
      if (now >= record.pendingEpoch && now - record.pendingEpoch >= interval) {
        Serial.print(F("Unacknowledged reminder expired safely: #"));
        Serial.println(record.id);
        record.reminderPending = 0;
        record.pendingEpoch = 0;
        if (acknowledgedId_ == record.id) acknowledgedId_ = 0;
        while (record.nextReminderEpoch <= now)
          record.nextReminderEpoch += interval;
        changed = true;
      }
    } else if (now >= record.nextReminderEpoch) {
      const uint32_t lateBy = now - record.nextReminderEpoch;
      if (lateBy >= interval) {
        const uint32_t skipped = lateBy / interval + 1;
        record.nextReminderEpoch += skipped * interval;
        Serial.print(F("Missed reminder skipped; schedule #")); Serial.println(record.id);
      } else {
        record.reminderPending = 1;
        record.pendingEpoch = record.nextReminderEpoch;
        record.nextReminderEpoch += interval;
        Serial.print(F("Reminder due for schedule #")); Serial.println(record.id);
      }
      changed = true;
    }
    ++index;
  }
  if (changed) saveDatabase();
}

void Schedule::loop() {
  const uint32_t tick = millis();
  if (hasPolledRtc_ && (uint32_t)(tick - lastRtcPoll_) < 250UL) return;
  hasPolledRtc_ = true;
  lastRtcPoll_ = tick;

  uint32_t now;
  if (!readRtc(now)) {
    if (rtcReady_) Serial.println(F("ERROR: DS3231 unavailable; schedule clock paused."));
    rtcReady_ = false;
    return;
  }
  rtcReady_ = true;
  currentEpoch_ = now;
  if (bootRecoveryPending_) {
    recoverAfterRestart(now);
    bootRecoveryPending_ = false;
  }
  processSchedules(now);
}
