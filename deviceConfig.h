#ifndef DEVICE_CONFIG_H
#define DEVICE_CONFIG_H

#include <Arduino.h>

// Initial mode used only when no valid mode is stored in EEPROM.
#ifndef TEST_MODE
#define TEST_MODE 1
#endif

enum class TimeSchedule : uint8_t {
  EveryFourHr = 4,
  EverySixHr = 6,
  EveryEightHr = 8,
  EveryTwelveHr = 12
};

enum class DurationType : uint8_t { Days, Weeks, Months };

// Medication servo wiring. All schedules share the single IR sensor below.
#define ServoFourHr 5
#define ServoSixHr 6
#define ServoEightHr 4
#define ServoTwelveHr 7
#define ServoSpoon 3

#define IR_SHARED 10

// Menu controls and the separate mode/menu-entry button.
#define BtnNext 41
#define BtnEnter 43
#define BtnSave 45
#define BtnBack 47
#define BtnMode 39

#define LEDgreen 44
#define LEDred 42
#define Relay 48
#define Buzzer 40

#define LCD_I2C_ADDRESS 0x27
#define LCD_COLUMNS 20
#define LCD_ROWS 4

// Continuous-rotation Servo.write() commands: 180 and 0 run in opposite directions.
constexpr uint8_t SERVO_FORWARD = 180;
constexpr uint8_t SERVO_REVERSE = 0;
constexpr uint8_t SPOON_HOME = 0;
constexpr uint8_t SPOON_DISPENSE = 110;  
constexpr uint8_t IR_ACTIVE_LEVEL = LOW;

#endif
