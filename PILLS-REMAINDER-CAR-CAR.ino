#include "SchedulingModule.h"
#include "DispenseModule.h"
#include "DisplayModule.h"

Schedule medicationSchedule;
Controller dispensingController;
DisplayController userDisplay;
// C++ Porgramming language
void setup() {
  Serial.begin(115200);
  medicationSchedule.begin();
  dispensingController.begin(x);
  userDisplay.begin();
}

void loop() {
  medicationSchedule.loop();
  userDisplay.loop(medicationSchedule);
  dispensingController.loop(medicationSchedule);
}
