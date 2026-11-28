#pragma once

// Temperatura e umidita' correnti (sensore SHT30 interno). Non si tiene storico.
extern float curTemp;
extern float curHum;

void readSensor();
