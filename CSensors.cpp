
#include "CSensors.h"
#include "claudeWidget.h"
#include "secrets.h"



#include <WiFi.h>

//IPAddress sqlServerAddr(192,168,10,20);  // IP of the MySQL *server* here

HTTPClient http;
WebServer   httpServer( 80 );
CSensors  sensors;


static void httpRoot() 
{
  String html;
  
  
  html  = "<!DOCTYPE html><html><head><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
  html += "<link rel=\"icon\" href=\"data:,\">";
  html += "<style>html { font-family: Helvetica; display: inline-block; margin: 0px auto; text-align: center;}";
  html += ".button { background-color: #4CAF50; border: none; color: white; padding: 16px 40px; text-decoration: none; font-size: 30px; margin: 2px; cursor: pointer;}";
  html += ".button2 { background-color: #555555; }</style></head>";
  html += "<body><h1>Weather station</h1>";

  // Display GPIO 26 controls
/*  html += "<p>GPIO 26 - State " + output26State + "</p>";

  if (output26State == "off") {
    html += "<p><a href=\"/26/on\"><button class=\"button\">ON</button></a></p>";
  } else {
    html += "<p><a href=\"/26/off\"><button class=\"button button2\">OFF</button></a></p>";
  }

  // Display GPIO 27 controls
  html += "<p>GPIO 27 - State " + output27State + "</p>";
  if (output27State == "off") {
    html += "<p><a href=\"/27/on\"><button class=\"button\">ON</button></a></p>";
  } else {
    html += "<p><a href=\"/27/off\"><button class=\"button button2\">OFF</button></a></p>";
  }
*/

  html += "</body></html>";

  httpServer.send( 200, "text/html", html );
}

void httpGeiger()
{
  uint32_t cpm = 0;

  cpm = httpServer.arg( "cpm" ).toInt();

  sensors.sqlRadiation              = cpm *0.00812;
  getLocalTime( &sensors.sqlRadiationReadDateTime );
  sensors.dataChanged = 1;

  httpServer.send( 200, "text/plain", "ok" );
}

void httpEnv()
{
  uint32_t    sensorId;
  float       temperature;
  float       humidity;
  float       lux;
  float       voltage;

  sensorId = httpServer.arg( "sensorId" ).toInt();

  if( sensorId < 4 )
  {
    sensors.sqlTemperature[sensorId]  = httpServer.arg( "temperature" ).toFloat();
    sensors.sqlHumidity[sensorId]     = httpServer.arg( "humidity" ).toFloat();
    sensors.sqlLux[sensorId]          = httpServer.arg( "lux" ).toFloat();
    sensors.sqlVoltage[sensorId]      = httpServer.arg( "voltage" ).toFloat();
    getLocalTime( &sensors.sqlDateTime[sensorId] );
    sensors.dataChanged = 1;
  }

  httpServer.send( 200, "text/plain", "ok" );
}

//missing or empty value - unknown
static float httpPercent( const char *name )
{
  float percent;

  if( httpServer.arg( name ).length() == 0 )
  {
    return -1;
  }

  percent = httpServer.arg( name ).toFloat();

  return ( percent >= 0 && percent <= 999 ) ? percent : -1;
}

static time_t httpTime( const char *name )
{
  return (time_t)strtoll( httpServer.arg( name ).c_str(), NULL, 10 );
}

//claude usage pushed by pc widget
void httpClaude()
{
  int mood;

  mood = claudeMoodFromName( httpServer.arg( "mood" ).c_str() );

  if( mood < 0 )
  {
    httpServer.send( 400, "text/plain", "unknown mood" );
    return;
  }

  claudeSetUsage( mood, httpPercent( "p5" ), httpTime( "r5" ), httpPercent( "p7" ), httpTime( "r7" ) );
  sensors.dataChanged = 1;

  httpServer.send( 200, "text/plain", "ok" );
}

CSensors::CSensors()
{
  dataChanged     = 0;
  owForecastReady = 0;
  owConditionId   = 0;
  owSunrise       = 0;
  owSunset        = 0;

  owAPIKey = OPENWEATHER_API_KEY;
  owLat    = "50.005504";
  owLon    = "18.948541";

}

int CSensors::registerWebServer()
{
  httpServer.on( "/",                     httpRoot );
  httpServer.on( "/sensors/geiger.html",  httpGeiger );
  httpServer.on( "/sensors/env.html",     httpEnv );
  httpServer.on( "/claude/usage.html",    httpClaude );
  httpServer.begin();

  return 0;
}

int CSensors::httpHandleClient()
{
  httpServer.handleClient();
  return 0;
}

int CSensors::owGetData()
{
  owReadAttemptMillis = millis();

  if( ow.getForecast( &owForecast, owAPIKey, owLat, owLon, "metric" , "en" ) )
  {
    owReadMillis    = millis();
    owForecastReady = 1;
    
    return 0;    
  }
  else
  {
    return 1;
  }  
}

int CSensors::owApplyData()
{
  if( !owForecastReady )
  {
    return 0;
  }

  owForecastReady       = 0;

  owCurTemperature      = owForecast.temp[0];
  owCurPressure         = owForecast.pressure[0];
  owIcon                = owForecast.icon[0];
  owWeatherDescription  = owForecast.description[0]; //main[0] description[0];  //city_name :)
  owConditionId         = owForecast.id[0];
  owSunrise             = owForecast.sunrise;
  owSunset              = owForecast.sunset;
  dataChanged           = 1;

  return 1;
}

int CSensors::sqlGetData()
{
/*  int            rv;
  char           request[256];
  int            sensorId;
  int            i;
  int            responseCode;
  float          cpm;

  String         responseStr;
  String         values[6];
  int            tokenIdx;
  int            valueIdx;
 
  rv = 0;

  sqlReadAttemptMillis = millis();


  //read sensors
  for( sensorId = 1; sensorId < 4; sensorId++ )
  {
    sprintf( request, "http://192.168.10.20/ih/sensorsSelect.php?sensor_id=%d", sensorId );

    http.begin( request );
    responseCode = http.GET();
    if( responseCode > 0 )
    {
      responseStr = http.getString();

      for( valueIdx = 0; valueIdx < 6; valueIdx++ )
      {
        if( responseStr.length() > 0 )
        {
          tokenIdx = responseStr.indexOf( ';' );
          
          if( tokenIdx != -1 )
          {
            
            values[valueIdx] = responseStr.substring( 0, tokenIdx );
            responseStr = responseStr.substring( tokenIdx + 1 );
          }
          else
          {
            values[valueIdx] = responseStr;
          }

          //Serial.printf( "|%s|\n", values[valueIdx].c_str() );
        }
      }

      strptime( values[1].c_str(), "%Y-%m-%d %H:%M:%S", &sqlDateTime[sensorId - 1] );
        
      sqlTemperature[sensorId - 1]  = atof( values[2].c_str() );
      sqlHumidity[sensorId - 1]     = atof( values[3].c_str() );
      sqlLux[sensorId - 1]          = atof( values[4].c_str() );
      sqlVoltage[sensorId - 1]      = atof( values[5].c_str() );

      sqlReadMillis = millis();

    }
    else
    {
      rv |= 1;
    }
    
    http.end();

  }

  //read radiation
  strcpy( request, "http://192.168.10.20/ih/geigerSelect.php" );

  http.begin( request );
  responseCode = http.GET();

  if( responseCode > 0 )
  {
    responseStr = http.getString();

    for( valueIdx = 0; valueIdx < 3; valueIdx++ )
    {
      if( responseStr.length() > 0 )
      {
        tokenIdx = responseStr.indexOf( ';' );
          
        if( tokenIdx != -1 )
        {
            
          values[valueIdx] = responseStr.substring( 0, tokenIdx );
          responseStr = responseStr.substring( tokenIdx + 1 );
        }
        else
        {
          values[valueIdx] = responseStr;
        }

        //Serial.printf( "|%s|\n", values[valueIdx].c_str() );
      }
    }

    strptime( values[1].c_str(), "%Y-%m-%d %H:%M:%S", &sqlRadiationDateTime );
        
    cpm           = atof( values[2].c_str() );
    sqlRadiation  = cpm *0.00812;
    sqlReadMillis = millis(); 

  }else
  {
    rv |= 1;
  }
  
  http.end();
  return rv;
  */

  return 0;
}

int CSensors::checkDataTimeout( struct tm *dataTime, time_t secondsToTimeout )
{
  int     rv;
  time_t  dataTimeT;
  time_t  currentTimeT;
  
  dataTimeT     = mktime( dataTime );
  currentTimeT  = DateTime.now();

  if( currentTimeT > dataTimeT + secondsToTimeout )
  {
    return 1;
  }
  else
  {
    return 0;
  }
}
