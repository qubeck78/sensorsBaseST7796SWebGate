#ifndef _CSENSORS_H
#define _CSENSORS_H

#include <Arduino.h>
#include <time.h>

#include <JSON_Decoder.h>
#include <OpenWeather.h>
#include <HTTPClient.h>
#include <WebServer.h>

#include "ESPDateTime.h"


class CSensors
{
  private:

  OW_Weather             ow;
  OW_forecast            owForecast;
  volatile int           owForecastReady;

  public:

  String                 owAPIKey;
  String                 owLat;
  String                 owLon;

  CSensors();

  //set when new data arrives, screen needs full redraw
  volatile int    dataChanged;

  unsigned long   owReadAttemptMillis;
  unsigned long   owReadMillis;
  volatile float  owCurTemperature;
  volatile float  owCurPressure;
  String          owIcon;
  String          owWeatherDescription;
  int             owConditionId;  //0 - no data yet
  uint32_t        owSunrise;
  uint32_t        owSunset;
  
  unsigned long   sqlReadAttemptMillis;
  unsigned long   sqlReadMillis;
  
  float           sqlTemperature[4];
  float           sqlHumidity[4];
  float           sqlLux[4];
  float           sqlVoltage[4];
  struct tm       sqlDateTime[4];

  float           sqlRadiation;
  struct tm       sqlRadiationReadDateTime;
  
  int registerWebServer();
  int httpHandleClient();
  //downloads forecast, can be called from another task
  int owGetData();
  //copies downloaded forecast to the fields above, only for the main loop, returns 1 if there was new data
  int owApplyData();
  int sqlGetData();

  int checkDataTimeout( struct tm *dataTime, time_t secondsToTimeout );
  
};

#endif
