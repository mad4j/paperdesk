#include "sensor.h"
#include <M5EPD.h>
#include "config.h"

float curTemp = 0;
float curHum = 0;

void readSensor() {
  M5.SHT30.UpdateData();
  curTemp = M5.SHT30.GetTemperature() + TEMP_OFFSET;
  curHum = M5.SHT30.GetRelHumidity();
}
