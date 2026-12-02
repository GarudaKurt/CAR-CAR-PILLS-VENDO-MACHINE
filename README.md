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

<<<<<<< HEAD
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
| Disinfection relay control | 48 | Yellow |
| Buzzer control | 40 | Green |
| Green LED | 44 | Blue |
| Red LED | 42 | Green |
| LCD SDA | 20 (SDA) | Violet |
| LCD SCL | 21 (SCL) | Gray |
| DS3231 RTC SDA | 20 (SDA) | White |
| DS3231 RTC SCL | 21 (SCL) | Brown |

The LCD and RTC share the Mega's I²C bus: both SDA leads connect to pin 20 and both SCL leads connect to pin 21. The listed wire colors identify the individual jumper leads from the remote README; the signals remain electrically shared.

All buttons use `INPUT_PULLUP`: connect one side to the assigned pin and the other side to GND. A pressed button reads LOW. The shared IR sensor is configured active-low; change `IR_ACTIVE_LEVEL` in `deviceConfig.h` if its output polarity differs.

### Shared IR sensor wiring and behavior

Use one IR sensor only. Connect its digital output to **pin 10**, power it according to the sensor module's rating, and connect its ground to the controller ground. Position the sensor where pills from every dispensing mechanism pass through its detection area. The former per-servo IR pins 11, 12, and 13 are not used as IR inputs.

The controller reads the shared sensor only while a medication servo is dispensing. Since dispensing is serialized, the selected servo runs continuously until the shared IR sensor detects an item; that detection immediately detaches the active servo while the other servos remain detached. There is no elapsed-time stop for the medication servo. If the sensor does not detect an item, the servo continues running, so verify sensor alignment and operation before relying on the dispenser.
=======
| Function | Pin |
| --- | ---: |
| NEXT button | 41 Yellow Wire|
| PREVIOUS button | 43 Green Wire|
| SAVE / confirm / reminder acknowledgment button | 45 Blue Wire|
| BACK / cancel button | 47 Violet Wire|
| MODE / schedule-menu button | 39 Orange Wire|
| Every 4 hours servo / IR sensor | 5 Green Wire / 11 Green Wire |
| Every 6 hours servo / IR sensor | 6 Yellow Wire / 12 Yellow Wire |
| Every 8 hours servo / IR sensor | 4 Blue Wire / 10 Blue Wire |
| Every 12 hours servo/ IR sensor | 7 Orange Wire / 13 Orange Wire |
| Spoon servo | 3 Violet Wire |
| Relay / buzzer | 40 Yellow / 42 Green |
| Green LED / red LED | 44 Blue / 46 Green |
| LCD I2C | 21 SDA VIOLET / 22 SCL GRAY |
| RTC I2C | SDA WHITE / SCL BROWN |
All buttons use `INPUT_PULLUP`: connect one side to the assigned pin and the other side to GND. A pressed button reads LOW. The IR sensors are configured active-low; change `IR_ACTIVE_LEVEL` in `deviceConfig.h` if your sensor output polarity differs.
>>>>>>> refs/remotes/origin/main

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

Open the menu by holding MODE for 15 seconds. The main menu includes **Add Schedule**, **View Schedules**, **Delete Schedules**, and **Exit**.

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
    |      +-- PRODUCTION: Select 1-30 calendar days
    |      |     +-- Select AM or PM
    |      |     +-- Select start hour (12:00 to 11:00)
    |      |     +-- SAVE: store schedule
    |      |
    |      +-- TEST: Select duration type/value
    |            +-- Days: 1, 3, or 5
    |            +-- Weeks: 1, 2, or 3
    |            +-- Months: 1, 6, or 12
    |            +-- SAVE: store schedule
    |
    +-- View Schedules
    |      +-- View Details
    |
    +-- Delete Schedules
    |      +-- Highlight a schedule with NEXT
    |      +-- Press ENTER to open confirmation
    |      +-- SAVE: confirm deletion
    |      +-- BACK: cancel deletion
    |
    +-- Exit
```

The 20×4 LCD shows three options at a time when a list is longer than the available rows. The `>` marker moves with the selected option. Use NEXT to move downward and wrap to the first option after the last; press ENTER to select.

To add a schedule in **Production Mode**:

1. Select **Add Schedule**, choose an interval of **4, 6, 8, or 12 hours**, and press ENTER or SAVE.
2. Choose the number of active calendar days from **1 to 30**, then confirm.
3. Select **AM** or **PM**, then choose a start hour from **12:00** through **11:00** using NEXT.
4. Press SAVE on the selected start hour to store the schedule in EEPROM. BACK returns to the previous step.

The DS3231 creation date is the first schedule calendar date. The selected start hour is the daily interval anchor, and each next reminder is calculated by adding the selected 4/6/8/12-hour interval. If a start occurrence has already passed, elapsed occurrences are skipped and the next future occurrence is used. The schedule expires at midnight after the selected number of calendar dates: for example, a three-day schedule created on December 2 expires at 00:00 on December 5, regardless of its start hour. There is no immediate catch-up dispense for a dose missed while the controller was powered off.

For example, if created before 8:00 AM on December 2 with a 4-hour interval for three days, reminders are due at 8:00 AM, 12:00 PM, 4:00 PM, and 8:00 PM on December 2; then at midnight, 4:00 AM, 8:00 AM, noon, 4:00 PM, and 8:00 PM on December 3 and 4. The schedule expires at the start of December 5.

In **Test Mode**, the previous duration type and value menu remains available (Days 1/3/5, Weeks 1/2/3, Months 1/6/12), and the configured accelerated reminder intervals remain unchanged.

Select **View Schedules** to browse active schedules and open their details. To remove one, select **Delete Schedules** from the main menu. The LCD shows up to three schedule choices with a `>` cursor; use NEXT to move the cursor through the list, then ENTER to open the confirmation prompt. Press SAVE to delete the highlighted schedule from EEPROM, or BACK to cancel and return to the delete list. When the final schedule is deleted, the controller returns to the main menu. Expired schedules are removed from EEPROM automatically.

The firmware stores up to 12 active schedule records. Each record stores its ID, interval, creation timestamp/date, optional 24-hour start hour, duration, expiration timestamp, next reminder, pending reminder, last successful completion timestamp, and dispensing-in-progress flag. EEPROM uses two checksummed banks with generation numbers so a power interruption during a write leaves the previous valid schedule database available. Version 1 records are migrated without discarding existing schedules. A pending reminder restored after restart still requires a fresh SAVE acknowledgment. If power fails after dispensing has started, the interrupted occurrence is skipped after reboot to prevent it from being dispensed a second time.

## Reminder intervals

| Selection | PRODUCTION interval | TEST interval |
| --- | ---: | ---: |
| Every 4 Hours | 4 hours | 5 minutes |
| Every 6 Hours | 6 hours | 6 minutes |
| Every 8 Hours | 8 hours | 8 minutes |
| Every 12 Hours | 12 hours | 10 minutes |

TEST mode preserves the selected 4/6/8/12-hour configuration while shortening the runtime interval. The 4-hour and 8-hour mappings remain 5 and 8 minutes; the 6-hour interval is 6 minutes and the 12-hour interval is 10 minutes.

## Dispensing behavior

In standby, the green LED on pin 44 stays on while the red LED on pin 42 and buzzer on pin 40 stay off. When a schedule becomes due, the controller blinks the red LED every 500 ms and plays a brief 880 Hz beep synchronized with each red-on pulse while waiting for acknowledgment. The beep lasts 120 ms, so it does not sound continuously. The buzzer stops when the reminder is acknowledged; red remains on during dispensing, and green returns when the workflow finishes. The interval selects the matching medication servo. The 4- and 12-hour servos use the forward command (`Servo.write(180)`); the 6- and 8-hour servos use the reverse command (`Servo.write(0)`). These are direction/speed commands for continuous-rotation servos, not exact angular positions. Only one medication servo can run at a time; the selected servo runs continuously until the shared IR sensor on pin 10 detects an item and detaches it. The medication servo has no elapsed-time stop; if the sensor fails to detect an item, the servo continues running.

After an IR hit, the medication servo detaches immediately. The controller waits 2 seconds without blocking, then moves the Spoon to its configured dispense command (`SPOON_DISPENSE`, currently 110), holds for 4 seconds, and returns to `SPOON_HOME` (0). The disinfection relay then runs for 10 seconds and turns off. Multiple due schedules are handled one at a time. Missed intervals are skipped; unacknowledged pending reminders expire after one interval and never cause automatic dispensing.

`Servo.detach()` stops the servo control pulses; it does not switch off servo power. Verify MG995 behavior on the assembled device before relying on it as the only stop mechanism.

## LCD and Serial Monitor

The normal LCD screen shows the DS3231 date/time, `MODE: TEST` or `MODE: PRODUCTION`, the number of active schedules, and any due schedule. Schedule detail pages show the interval, duration, configured start hour for Production schedules, expiration, and next due time.

Open the Serial Monitor at **115200 baud** for RTC errors, mode changes, EEPROM migration/bank generation, schedule creation with next due and expiry times, reminders, acknowledgments, restart skips, dispensing, IR detection, Spoon movement, and relay events.

## Code organization

- `SchedulingModule` reads the DS3231, calculates intervals/expiration, maintains pending reminders, and stores schedule records in EEPROM.
- `DisplayModule` handles the LCD, buttons, menus, mode selection, and reminder acknowledgment.
- `DispenseModule` runs the non-blocking servo, IR, Spoon, buzzer, and relay workflow.
- `deviceConfig.h` contains hardware pins and LCD address.
