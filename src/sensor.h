#pragma once

// Temperatura e umidita' correnti (sensore SHT30 interno). Lo storico e' in history.cpp.
extern float curTemp;
extern float curHum;

void readSensor();
