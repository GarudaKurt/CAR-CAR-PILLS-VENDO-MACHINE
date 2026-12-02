#include "DispenseModule.h"

namespace {
constexpr uint32_t kSpoonDelayMs = 2000UL;
constexpr uint32_t kSpoonHoldMs = 4000UL;
constexpr uint32_t kDisinfectionMs = 10000UL;
constexpr uint32_t kReminderLedBlinkMs = 500UL;
constexpr uint32_t kReminderBeepDurationMs = 120UL;
constexpr unsigned int kReminderToneHz = 880;
}

uint8_t Controller::servoPin(TimeSchedule interval) const {
  switch (interval) {
    case TimeSchedule::EveryFourHr: return ServoFourHr;
    case TimeSchedule::EverySixHr: return ServoSixHr;
    case TimeSchedule::EveryEightHr: return ServoEightHr;
    case TimeSchedule::EveryTwelveHr: return ServoTwelveHr;
  }
  return 0;
}

void Controller::begin() {
  pinMode(IR_SHARED, INPUT_PULLUP);
  medicationServo_.detach();
  spoonServo_.attach(ServoSpoon);
  spoonServo_.write(SPOON_HOME);
  pinMode(Relay, OUTPUT);
  digitalWrite(Relay, LOW);
  pinMode(Buzzer, OUTPUT);
  digitalWrite(Buzzer, LOW);
  pinMode(LEDgreen, OUTPUT);
  pinMode(LEDred, OUTPUT);
  digitalWrite(LEDgreen, HIGH);
  digitalWrite(LEDred, LOW);
  noTone(Buzzer);
  Serial.println(F("Dispensing controller ready; one medication servo at a time, shared IR sensor on pin 10."));
}

void Controller::enterAwaitAcknowledgment(const ScheduleRecord &record) {
  activeScheduleId_ = record.id;
  state_ = State::AwaitAcknowledgment;
  const uint32_t now = millis();
  buzzerStartedAt_ = now;
  lastLedToggle_ = now;
  buzzerOn_ = false;
  redLedOn_ = false;
  noTone(Buzzer);
  Serial.print(F("Reminder active; waiting for SAVE acknowledgment, schedule #"));
  Serial.println(record.id);
}

void Controller::startDispensing(const ScheduleRecord &record) {
  const TimeSchedule interval = (TimeSchedule)record.intervalHours;
  activeServoPin_ = servoPin(interval);
  activeScheduleId_ = record.id;
  const uint8_t direction = (interval == TimeSchedule::EverySixHr ||
                             interval == TimeSchedule::EveryEightHr)
                                ? SERVO_REVERSE
                                : SERVO_FORWARD;
  Serial.print(F("Attaching servo pin ")); Serial.println(activeServoPin_);
  medicationServo_.attach(activeServoPin_);
  medicationServo_.write(direction);
  Serial.print(F("Servo started for schedule #")); Serial.print(record.id);
  Serial.print(F("; direction command ")); Serial.println(direction);
  state_ = State::Dispensing;
  buzzerOn_ = false;
  noTone(Buzzer);
}

void Controller::finishCurrent(Schedule &schedule, bool success) {
  medicationServo_.detach();
  digitalWrite(Relay, LOW);
  noTone(Buzzer);
  buzzerOn_ = false;
  if (success) Serial.println(F("Dispensing and disinfection workflow complete."));
  schedule.completeCurrent(activeScheduleId_, success);
  activeScheduleId_ = 0;
  activeServoPin_ = 0;
  state_ = State::Ready;
}

void Controller::loop(Schedule &schedule) {
  ScheduleRecord currentRecord;
  const bool hasCurrent = schedule.current(currentRecord);

  if (state_ == State::Ready && hasCurrent)
    enterAwaitAcknowledgment(currentRecord);

  if (state_ == State::AwaitAcknowledgment) {
    if (!hasCurrent) {
      noTone(Buzzer);
      buzzerOn_ = false;
      activeScheduleId_ = 0;
      state_ = State::Ready;
    } else {
      if (currentRecord.id != activeScheduleId_)
        enterAwaitAcknowledgment(currentRecord);
      if (hasCurrent && schedule.isAcknowledged(currentRecord.id) &&
          schedule.markDispensingStarted(currentRecord.id))
        startDispensing(currentRecord);
    }
  }

  if (state_ == State::Dispensing) {
    if (digitalRead(IR_SHARED) == IR_ACTIVE_LEVEL) {
      Serial.print(F("Item detected by shared IR sensor on pin ")); Serial.print(IR_SHARED);
      Serial.println(F("; medication servo detached. Spoon will move after 2 seconds."));
      medicationServo_.detach();
      stateStarted_ = millis();
      state_ = State::SpoonDelay;
    }
  }

  if (state_ == State::SpoonDelay &&
      (uint32_t)(millis() - stateStarted_) >= kSpoonDelayMs) {
    spoonServo_.write(SPOON_DISPENSE);
    Serial.print(F("2-second IR response wait complete; Spoon servo to "));
    Serial.print(SPOON_DISPENSE);
    Serial.println(F(" degrees for 4 seconds."));
    stateStarted_ = millis();
    state_ = State::SpoonHold;
  }

  if (state_ == State::SpoonHold &&
      (uint32_t)(millis() - stateStarted_) >= kSpoonHoldMs) {
    spoonServo_.write(SPOON_HOME);
    Serial.println(F("Spoon servo returned to 0 degrees; disinfection relay ON."));
    digitalWrite(Relay, HIGH);
    stateStarted_ = millis();
    state_ = State::RelayActive;
  }

  if (state_ == State::RelayActive &&
      (uint32_t)(millis() - stateStarted_) >= kDisinfectionMs) {
    Serial.println(F("Disinfection relay OFF after 10 seconds."));
    digitalWrite(Relay, LOW);
    finishCurrent(schedule, true);
  }

  updateIndicators();
}

void Controller::updateIndicators() {
  const uint32_t now = millis();
  if (state_ == State::AwaitAcknowledgment) {
    digitalWrite(LEDgreen, LOW);
    if ((uint32_t)(now - lastLedToggle_) >= kReminderLedBlinkMs) {
      lastLedToggle_ = now;
      redLedOn_ = !redLedOn_;
      digitalWrite(LEDred, redLedOn_ ? HIGH : LOW);
      if (redLedOn_) {
        tone(Buzzer, kReminderToneHz);
        buzzerOn_ = true;
        buzzerStartedAt_ = now;
      } else if (buzzerOn_) {
        noTone(Buzzer);
        buzzerOn_ = false;
      }
    }

    if (buzzerOn_ &&
        (uint32_t)(now - buzzerStartedAt_) >= kReminderBeepDurationMs) {
      noTone(Buzzer);
      buzzerOn_ = false;
    }
    return;
  }

  noTone(Buzzer);
  buzzerOn_ = false;
  redLedOn_ = state_ != State::Ready;
  digitalWrite(LEDred, redLedOn_ ? HIGH : LOW);
  digitalWrite(LEDgreen, state_ == State::Ready ? HIGH : LOW);
}
