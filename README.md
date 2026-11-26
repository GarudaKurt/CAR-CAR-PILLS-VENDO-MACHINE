# Pill Reminder and Dispensing Controller

Arduino Mega-class pill reminder controller with a DS3231 RTC, 20×4 I²C LCD, menu-driven schedule setup, EEPROM persistence, buzzer reminders, and servo dispensing.

## Hardware and libraries

- Arduino Mega 2560 or compatible board with the listed pins and internal EEPROM.
- DS3231 RTC connected over I²C and Adafruit `RTClib` (`#include "RTClib.h"`, `RTC_DS3231 rtc`). The scheduler uses `rtc.begin()`, `rtc.lostPower()`, and `rtc.now()` for RTC setup and time reads.
- 20×4 I²C LCD and the `LiquidCrystal_I2C` Arduino library.
- Four continuous-rotation medication servos, one Spoon servo, one shared active-low IR sensor, five buttons, a buzzer, a relay, and LEDs.

Install Adafruit RTClib and its Adafruit BusIO dependency through the Arduino Library Manager.

The LCD address defaults to `0x27`. Change `LCD_I2C_ADDRESS` in `deviceConfig.h` to `0x3F` if that is the address of your LCD backpack. The RTC uses I²C address `0x68`. Connect the RTC and LCD to the board's SDA/SCL pins and share ground. On a Mega 2560, SDA/SCL are pins 20/21.

The sketch reads but does not set the DS3231 clock. Set its date and time before use and clear its oscillator-stop flag. Scheduling pauses if the RTC is missing, invalid, or has its oscillator-stop flag set.

## Pin assignments and jumper wire colors

The table keeps the GPIO assignments used by the local firmware and applies the wire colors from the supplied remote README by component. Use the local pin numbers below when wiring this version.

| Function | Mega pin | Jumper wire color |
| --- | ---: | --- |
| NEXT button | 41 | Yellow |
| ENTER / select button | 43 | Green |
| SAVE / confirm / reminder acknowledgment button | 45 | Blue |
| BACK / cancel button | 47 | Violet |
| MODE / schedule-menu button | 39 | Orange |
| Every 4 hours medication servo signal | 5 | Green |
| Every 6 hours medication servo signal | 6 | Yellow |
| Every 8 hours medication servo signal | 4 | Blue |
| Every 12 hours medication servo signal | 7 | Orange |
| Shared IR item sensor output | 10 | Blue |
| Spoon servo signal | 3 | Violet |
| Disinfection relay control | 40 | Yellow |
| Buzzer control | 46 | Green |
| Green LED | 49 | Blue |
| Red LED | 48 | Green |
| LCD SDA | 20 (SDA) | Violet |
| LCD SCL | 21 (SCL) | Gray |
| DS3231 RTC SDA | 20 (SDA) | White |
| DS3231 RTC SCL | 21 (SCL) | Brown |

The LCD and RTC share the Mega's I²C bus: both SDA leads connect to pin 20 and both SCL leads connect to pin 21. The listed wire colors identify the individual jumper leads from the remote README; the signals remain electrically shared.

All buttons use `INPUT_PULLUP`: connect one side to the assigned pin and the other side to GND. A pressed button reads LOW. The shared IR sensor is configured active-low; change `IR_ACTIVE_LEVEL` in `deviceConfig.h` if its output polarity differs.

### Shared IR sensor wiring and behavior

Use one IR sensor only. Connect its digital output to **pin 10**, power it according to the sensor module's rating, and connect its ground to the controller ground. Position the sensor where pills from every dispensing mechanism pass through its detection area. The former per-servo IR pins 11, 12, and 13 are not used as IR inputs.

The controller reads the shared sensor only while a medication servo is dispensing. Since dispensing is serialized, a detection stops the one active servo by detaching it; the other servos remain detached. If the sensor does not detect an item within 30 seconds, the active servo is detached by the timeout.

## Button controls

### Mode and menu access

Use the separate MODE button on pin 39 while on the normal screen and when no reminder is pending:

- Hold for **3 seconds to under 5 seconds, then release** to select TEST mode.
- Hold for **5 seconds to under 15 seconds, then release** to select PRODUCTION mode.
- Hold for **15 seconds** to open the schedule main menu. A 15-second hold does not change the mode.
- Holds under 3 seconds do not change the mode.

Mode is retained in EEPROM. Mode changes are ignored while a reminder is pending or dispensing is underway.

### Menu keys

| Button | Menu action |
| --- | --- |
| NEXT, pin 41 | Move the cursor to the next option or schedule; wraps from the last item to the first |
| ENTER, pin 43 | Select the highlighted menu option or open its details |
| SAVE, pin 45 | Save the configured schedule, confirm deletion, acknowledge a due reminder, and retain existing menu-confirm actions |
| BACK, pin 47 | Return to the previous screen or cancel |

Buttons are debounced in software. A short NEXT press moves one option on release. Holding NEXT for 3 seconds moves once, then repeats every 400 ms until release. Long holds do not add an extra short-press move. ENTER selects options on its debounced press edge. SAVE remains accepted for the existing menu-confirm actions, saves a configured schedule, confirms deletion, and acknowledges a due reminder on the normal screen.

## Schedule menu

Open the menu by holding MODE for 15 seconds. The menu includes **Add Schedule**, **View Schedules**, and **Exit**.

### LCD menu flow

```text
MAIN MENU
    |
    +-- Add Schedule
    |      |
    |      +-- Select Interval
    |      |     +-- Every 4 Hours
    |      |     +-- Every 6 Hours
    |      |     +-- Every 8 Hours
    |      |     +-- Every 12 Hours
    |      |
    |      +-- Select Duration
    |      |     +-- Days: 1, 3, or 5
    |      |     +-- Weeks: 1, 2, or 3
    |      |     +-- Months: 1, 6, or 12
    |      |
    |      +-- Save Schedule
    |
    +-- View Schedules
    |      +-- View Details
    |      +-- Delete Schedule (confirmation required)
    |
    +-- Exit
```

The 20×4 LCD shows three options at a time when a list is longer than the available rows. The `>` marker moves with the selected option. Use NEXT to move downward and wrap to the first option after the last; press ENTER to select.

To add a schedule:

1. Select **Add Schedule** and press SAVE.
2. Choose one fixed interval: **4, 6, 8, or 12 hours**. Press ENTER. The menu automatically proceeds to duration selection.
3. Choose **Days**, **Weeks**, or **Months** and press ENTER.
4. Choose a duration and press ENTER: Days are 1, 3, or 5; Weeks are 1, 2, or 3; Months are 1, 6, or 12.
5. Review the summary and press SAVE to create the schedule. BACK returns to the previous step.

The schedule starts at the DS3231's current date and time. Its first reminder is due one selected interval later. Its expiration timestamp is the activation time plus the selected duration. Month durations use calendar months and clamp to the last day of the target month when necessary (for example, January 31 plus one month expires on February's last day).

Select **View Schedules** with ENTER to browse active schedules. NEXT moves between schedules and detail pages. Press ENTER to open details or choose Delete; SAVE remains an alternate menu-confirm action and confirms deletion. BACK cancels. Expired schedules are removed from EEPROM automatically.

The firmware stores up to 12 active schedule records. Each record has a unique ID, interval, duration type/value, RTC start and expiration timestamps, next reminder time, and pending-reminder state. The EEPROM database has a version and checksum. Active schedules and pending reminders are restored after restart; a restored pending reminder still requires a fresh SAVE acknowledgment.

## Reminder intervals

| Selection | PRODUCTION interval | TEST interval |
| --- | ---: | ---: |
| Every 4 Hours | 4 hours | 5 minutes |
| Every 6 Hours | 6 hours | 6 minutes |
| Every 8 Hours | 8 hours | 8 minutes |
| Every 12 Hours | 12 hours | 12 minutes |

TEST mode preserves the selected 4/6/8/12-hour configuration while shortening the runtime interval. The existing 4-hour and 8-hour test mappings (5 and 8 minutes) are retained; the new 6- and 12-hour options use 6 and 12 minutes.

## Dispensing behavior

When a schedule becomes due, the scheduler records one pending reminder and the controller sounds the buzzer. Press SAVE on the normal screen to acknowledge it. The interval selects the matching medication servo. Only one medication servo can run at a time; the shared IR sensor on pin 10 is monitored while it runs and detaches the active servo as soon as an item is detected. If no item is detected within 30 seconds, the active servo detaches and that request ends without retrying.

After an IR hit, the Spoon moves to 180°, holds for 4 seconds, and returns to 0°. The disinfection relay then runs for 10 seconds and turns off. Multiple due schedules are handled one at a time. Missed intervals are skipped; unacknowledged pending reminders expire after one interval and never cause automatic dispensing.

`Servo.detach()` stops the servo control pulses; it does not switch off servo power. Verify MG995 behavior on the assembled device before relying on it as the only stop mechanism.

## LCD and Serial Monitor

The normal LCD screen shows the DS3231 date/time, `MODE: TEST` or `MODE: PRODUCTION`, the number of active schedules, and any due schedule. Menu screens show the available intervals, duration values, active schedule list, details, and delete confirmation.

Open the Serial Monitor at **115200 baud** for RTC errors, mode changes, EEPROM schedule saves/deletes, reminder activation, acknowledgment, servo operation, IR detection, timeout, Spoon movement, and relay events.

## Code organization

- `SchedulingModule` reads the DS3231, calculates intervals/expiration, maintains pending reminders, and stores schedule records in EEPROM.
- `DisplayModule` handles the LCD, buttons, menus, mode selection, and reminder acknowledgment.
- `DispenseModule` runs the non-blocking servo, IR, Spoon, buzzer, and relay workflow.
- `deviceConfig.h` contains hardware pins and LCD address.
