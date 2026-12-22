#include "aiBackground.h"
#include "aiScene.h"
#include "CSensors.h"

#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <qbkGf.h>
#include "ESPDateTime.h"
#include "FS.h"
#include "SD.h"

#include "esp32/rom/tjpgd.h"

#define AI_WIDTH              480
#define AI_HEIGHT             320

//service puts its logo in the bottom 25 rows, so a higher picture is requested and only the top part is shown
#define AI_PICTURE_HEIGHT     360

#define AI_JPEG_MAX_SIZE      ( 200 * 1024 )
#define AI_DECODER_POOL_SIZE  4096

//service allows one picture per 45 seconds, failed tries count too
#define AI_MIN_GAP_MILLIS     ( 60 * 1000UL )
#define AI_REFRESH_MILLIS     ( 60 * 60 * 1000UL )
#define AI_GIVE_UP_MILLIS     ( 15 * 60 * 1000UL )
#define AI_MAX_TRIES          5
#define AI_DOWNLOAD_MILLIS    45000UL

//brighter pictures are darkened to this average level ( 0 - 255 ), text on the screen is white
#define AI_MAX_AVERAGE        95

#define AI_TASK_IDLE          0
#define AI_TASK_RUNNING       1
#define AI_TASK_OK            2
#define AI_TASK_ERROR         3

extern const uint8_t  certBundleStart[] asm( "_binary_x509_crt_bundle_start" );
extern const uint8_t  certBundleEnd[]   asm( "_binary_x509_crt_bundle_end" );

extern CSensors       sensors;
extern tgfBitmap      bg1;
extern tgfBitmap      bg2;
extern int            currentUiBackgroundIdx;

//used by the task only while it is running, by the main loop otherwise
static uchar         *jpegBuf = NULL;
static uchar         *decoderPool = NULL;
static size_t         jpegSize;
static size_t         jpegPos;
static uint64_t       brightnessSum;
static char           taskPrompt[400];
static int            taskDownload;     //0 - picture from sd card is already in jpegBuf
static int            taskRetryAfter;   //seconds
static volatile int   taskState = AI_TASK_IDLE;

static taiScene       taskScene;
static taiScene       shownScene;
static int            active = 0;
static int            nextSetting = 0;
static int            tries = 0;
static int            savedTry = -1;    //which setting is checked on sd card, -1 - none
static int            savePending = 0;
static unsigned long  lastTryMillis = 0;
static unsigned long  waitMillis = 0;   //since last try


static UINT jpegInput( JDEC *jd, BYTE *buf, UINT count )
{
  if( count > jpegSize - jpegPos )
  {
    count = jpegSize - jpegPos;
  }

  //no buffer - skip data
  if( buf )
  {
    memcpy( buf, jpegBuf + jpegPos, count );
  }

  jpegPos += count;

  return count;
}

static UINT jpegOutput( JDEC *jd, void *bitmap, JRECT *rect )
{
  uchar   *src;
  ushort  *dest;
  int      x;
  int      y;

  src = (uchar*)bitmap;

  //rows below the screen are skipped
  for( y = rect->top; ( y <= rect->bottom ) && ( y < AI_HEIGHT ); y++ )
  {
    dest = &( (ushort*)bg2.buffer )[ y * AI_WIDTH + rect->left ];

    for( x = rect->left; x <= rect->right; x++ )
    {
      *dest++ = gfColor( src[0], src[1], src[2] );
      brightnessSum += ( src[0] * 77 + src[1] * 150 + src[2] * 29 ) >> 8;
      src += 3;
    }
  }

  return 1;
}

static int decodePicture()
{
  JDEC      jd;
  ushort   *pixel;
  uint32_t  average;
  uint32_t  scale;
  uint32_t  c;
  int       i;

  jpegPos       = 0;
  brightnessSum = 0;

  if( jd_prepare( &jd, jpegInput, decoderPool, AI_DECODER_POOL_SIZE, NULL ) != JDR_OK )
  {
    return 1;
  }

  if( ( jd.width != AI_WIDTH ) || ( jd.height != AI_PICTURE_HEIGHT ) )
  {
    return 2;
  }

  if( jd_decomp( &jd, jpegOutput, 0 ) != JDR_OK )
  {
    return 3;
  }

  average = brightnessSum / ( AI_WIDTH * AI_HEIGHT );

  if( average > AI_MAX_AVERAGE )
  {
    scale = 256 * AI_MAX_AVERAGE / average;
    pixel = (ushort*)bg2.buffer;

    for( i = 0; i < AI_WIDTH * AI_HEIGHT; i++ )
    {
      c = *pixel;
      *pixel++ = ( ( ( ( c >> 11 ) * scale ) >> 8 ) << 11 ) | ( ( ( ( ( c >> 5 ) & 63 ) * scale ) >> 8 ) << 5 ) | ( ( ( c & 31 ) * scale ) >> 8 );
    }
  }

  return 0;
}

static String urlEncode( const char *text )
{
  String  rv;
  char    buf[4];

  for( ; *text; text++ )
  {
    if( isalnum( *text ) )
    {
      rv += *text;
    }
    else
    {
      sprintf( buf, "%%%02X", (uchar)*text );
      rv += buf;
    }
  }

  return rv;
}

static int downloadPicture()
{
  static const char   *headers[] = { "Retry-After" };
  NetworkClientSecure  client;
  HTTPClient           httpImage;
  NetworkClient       *stream;
  unsigned long        startMillis;
  int                  code;
  int                  count;
  int                  size;

  client.setCACertBundle( certBundleStart, certBundleEnd - certBundleStart );

  //http 1.0 - no chunked encoding, connection is closed after the last byte
  httpImage.useHTTP10( true );
  httpImage.setReuse( false );
  httpImage.setConnectTimeout( 10000 );
  httpImage.setTimeout( 30000 );
  httpImage.collectHeaders( headers, 1 );

  if( !httpImage.begin( client, "https://image.pollinations.ai/prompt/" + urlEncode( taskPrompt ) + "?width=" + String( AI_WIDTH ) + "&height=" + String( AI_PICTURE_HEIGHT ) + "&seed=" + String( esp_random() % 1000000 ) ) )
  {
    return 1;
  }

  code = httpImage.GET();

  if( code != 200 )
  {
    taskRetryAfter = httpImage.header( "Retry-After" ).toInt();
    Serial.printf( "AI background: http %d, retry after %d s\n", code, taskRetryAfter );
    httpImage.end();
    return 2;
  }

  size        = httpImage.getSize();
  stream      = httpImage.getStreamPtr();
  startMillis = millis();
  jpegSize    = 0;

  while( stream->connected() || stream->available() )
  {
    count = stream->available();

    if( count > 0 )
    {
      if( jpegSize + count > AI_JPEG_MAX_SIZE )
      {
        httpImage.end();
        return 3;
      }

      count = stream->read( jpegBuf + jpegSize, count );

      if( count > 0 )
      {
        jpegSize += count;
      }
    }
    else
    {
      delay( 5 );
    }

    if( millis() - startMillis > AI_DOWNLOAD_MILLIS )
    {
      break;
    }
  }

  httpImage.end();

  if( ( size > 0 ) && ( jpegSize != (size_t)size ) )
  {
    return 4;
  }

  //unfinished file has no end marker
  if( ( jpegSize < 4 ) || ( jpegBuf[jpegSize - 2] != 0xff ) || ( jpegBuf[jpegSize - 1] != 0xd9 ) )
  {
    return 5;
  }

  return 0;
}

static void taskAiPicture( void *param )
{
  int rv;

  rv = 0;

  if( taskDownload )
  {
    rv = downloadPicture();
  }

  if( !rv )
  {
    rv = decodePicture();

    if( rv )
    {
      Serial.printf( "AI background: decode error %d\n", rv );
    }
  }

  taskState = rv ? AI_TASK_ERROR : AI_TASK_OK;

  vTaskDelete( NULL );
}

static int startTask( int download )
{
  taskDownload    = download;
  taskRetryAfter  = 0;
  taskState       = AI_TASK_RUNNING;

  //main loop runs on core 1
  if( xTaskCreatePinnedToCore( taskAiPicture, "taskAiPicture", 16384, NULL, 1, NULL, 0 ) != pdPASS )
  {
    taskState = AI_TASK_IDLE;
    return 1;
  }

  return 0;
}

static int sameWeather( taiScene *a, taiScene *b )
{
  return ( a->kind == b->kind ) && ( a->phase == b->phase );
}

static int getCurrentScene( taiScene *scene )
{
  time_t    now;
  struct tm timeinfo;

  if( !sensors.owConditionId || !sensors.owSunrise || !DateTime.isTimeValid() )
  {
    return 1;
  }

  now = DateTime.now();
  localtime_r( &now, &timeinfo );

  scene->kind   = aiKindFromConditionId( sensors.owConditionId );
  scene->phase  = aiPhaseFromTime( now, sensors.owSunrise, sensors.owSunset );
  scene->season = aiSeasonFromMonth( timeinfo.tm_mon );

  return 0;
}

static void savePicture()
{
  char  name[64];
  File  file;
  bool  ok;

  aiSceneFileName( &shownScene, name, sizeof( name ) );

  SD.mkdir( "/ai" );
  file = SD.open( name, FILE_WRITE );

  if( file )
  {
    ok = file.write( jpegBuf, jpegSize ) == jpegSize;
    file.close();

    if( !ok )
    {
      SD.remove( name );
    }
  }
}

//reads the next existing picture of the current weather to jpegBuf, returns 0 if ok
static int loadSavedPicture()
{
  char  name[64];
  File  file;

  while( ++savedTry < AI_SETTINGS )
  {
    taskScene.setting = ( nextSetting + savedTry ) % AI_SETTINGS;
    aiSceneFileName( &taskScene, name, sizeof( name ) );

    if( !SD.exists( name ) )
    {
      continue;
    }

    file = SD.open( name, FILE_READ );

    if( file )
    {
      jpegSize = file.size();

      if( ( jpegSize <= AI_JPEG_MAX_SIZE ) && ( file.read( jpegBuf, jpegSize ) == jpegSize ) )
      {
        file.close();
        return 0;
      }

      file.close();
    }
  }

  return 1;
}

//picture from sd card or standard background, returns 1 if screen needs full redraw
static int showFallback()
{
  //old picture of the same weather is still good
  if( active && sameWeather( &shownScene, &taskScene ) )
  {
    savedTry = -1;
    return 0;
  }

  if( !loadSavedPicture() )
  {
    startTask( 0 );
    return 0;
  }

  savedTry = -1;

  if( active )
  {
    active = 0;
    return 1;
  }

  return 0;
}

int aiInit()
{
  bg2.width             = AI_WIDTH;
  bg2.height            = AI_HEIGHT;
  bg2.flags             = 0;
  bg2.transparentColor  = 0;
  bg2.buffer            = osAlloc( AI_WIDTH * AI_HEIGHT * 2 );

  jpegBuf               = (uchar*)osAlloc( AI_JPEG_MAX_SIZE );
  decoderPool           = (uchar*)malloc( AI_DECODER_POOL_SIZE );
  nextSetting           = esp_random() % AI_SETTINGS;

  if( !bg2.buffer || !jpegBuf || !decoderPool )
  {
    jpegBuf = NULL;
    return 1;
  }

  return 0;
}

int aiIsActive()
{
  return active;
}

int aiLoop()
{
  tgfBitmap  tmp;
  taiScene   scene;
  char       name[64];

  if( !jpegBuf || ( taskState == AI_TASK_RUNNING ) )
  {
    return 0;
  }

  if( taskState == AI_TASK_OK )
  {
    taskState = AI_TASK_IDLE;

    tmp = bg1;
    bg1 = bg2;
    bg2 = tmp;

    active      = 1;
    shownScene  = taskScene;

    //standard background has to be loaded again after ai picture
    currentUiBackgroundIdx = -1;

    if( taskDownload )
    {
      //written in the next pass, after the picture is shown
      savePending = 1;
      tries       = 0;
      nextSetting = ( taskScene.setting + 1 ) % AI_SETTINGS;
      waitMillis  = AI_REFRESH_MILLIS;
    }

    savedTry = -1;

    return 1;
  }

  if( taskState == AI_TASK_ERROR )
  {
    taskState = AI_TASK_IDLE;

    if( taskDownload )
    {
      tries++;
      waitMillis = AI_MIN_GAP_MILLIS;

      if( taskRetryAfter > 60 )
      {
        waitMillis = min( taskRetryAfter, 3600 ) * 1000UL;
      }

      if( tries < AI_MAX_TRIES )
      {
        return 0;
      }

      tries       = 0;
      waitMillis  = max( waitMillis, AI_GIVE_UP_MILLIS );
    }
    else
    {
      //broken file, remove it and check the next one
      aiSceneFileName( &taskScene, name, sizeof( name ) );
      SD.remove( name );
    }

    return showFallback();
  }

  if( savePending )
  {
    savePending = 0;
    savePicture();
    return 0;
  }

  if( getCurrentScene( &scene ) )
  {
    return 0;
  }

  if( lastTryMillis && ( millis() - lastTryMillis < waitMillis ) )
  {
    //do not wait for the hourly picture if weather has changed
    if( !active || tries || ( waitMillis != AI_REFRESH_MILLIS ) || sameWeather( &shownScene, &scene ) || ( millis() - lastTryMillis < AI_MIN_GAP_MILLIS ) )
    {
      return 0;
    }
  }

  scene.setting = nextSetting;
  taskScene     = scene;
  lastTryMillis = millis();

  aiScenePrompt( &taskScene, taskPrompt, sizeof( taskPrompt ) );
  Serial.printf( "AI background: %s\n", taskPrompt );

  startTask( 1 );

  return 0;
}
