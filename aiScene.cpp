#include "aiScene.h"
#include <stdio.h>

int aiKindFromConditionId( int id )
{
  if( ( id >= 200 && id < 300 ) || id == 781 )
  {
    return AI_KIND_STORM;
  }

  if( ( id >= 300 && id < 400 ) || id == 500 )
  {
    return AI_KIND_DRIZZLE;
  }

  if( id == 511 || ( id >= 611 && id <= 616 ) )
  {
    return AI_KIND_SLEET;
  }

  if( ( id >= 502 && id <= 504 ) || id == 522 || id == 771 )
  {
    return AI_KIND_HEAVY_RAIN;
  }

  if( id >= 501 && id < 600 )
  {
    return AI_KIND_RAIN;
  }

  if( id >= 600 && id < 700 )
  {
    return AI_KIND_SNOW;
  }

  if( id >= 700 && id < 800 )
  {
    return AI_KIND_FOG;
  }

  switch( id )
  {
    case 800:
      return AI_KIND_CLEAR;

    case 801:
      return AI_KIND_FAIR;

    case 804:
      return AI_KIND_OVERCAST;
  }

  return AI_KIND_CLOUDY;
}

int aiPhaseFromTime( int64_t now, int64_t sunrise, int64_t sunset )
{
  const int64_t day = 86400;
  int64_t length;
  int64_t t;

  //sunrise and sunset can be from another day, only time of the day matters
  length  = ( ( sunset - sunrise ) % day + day ) % day;
  t       = ( ( now - sunrise ) % day + day ) % day;

  if( t >= day - 45 * 60 || t < 30 * 60 )
  {
    return AI_PHASE_DAWN;
  }

  if( t >= length + 40 * 60 )
  {
    return AI_PHASE_NIGHT;
  }

  if( t >= length - 10 * 60 )
  {
    return AI_PHASE_DUSK;
  }

  if( t >= length - 75 * 60 )
  {
    return AI_PHASE_SUNSET;
  }

  if( t < length / 2 - 90 * 60 )
  {
    return AI_PHASE_MORNING;
  }

  return ( t < length / 2 + 90 * 60 ) ? AI_PHASE_MIDDAY : AI_PHASE_AFTERNOON;
}

int aiSeasonFromMonth( int month )
{
  return ( ( month + 1 ) % 12 ) / 3;
}

void aiScenePrompt( taiScene *scene, char *buf, size_t size )
{
  static const char *kinds[AI_KINDS] = {
    "Clear sky", "Mostly clear sky with a few small clouds", "Scattered clouds", "Gray overcast sky", "Light rain", "Rain",
    "Heavy rain with dark clouds", "Thunderstorm with lightning", "Sleet, wet snow mixed with rain", "Snowfall", "Dense fog" };

  static const char *phases[AI_PHASES] = {
    "at night", "at dawn", "in the morning", "at midday", "in the afternoon", "in the late afternoon", "at dusk" };

  static const char *seasons[AI_SEASONS] = { "winter", "spring", "summer", "autumn" };

  static const char *settings[AI_SETTINGS] = {
    "central European countryside with a meadow, trees and a small lake",
    "small central European village",
    "old central European city" };

  static const char *plants[AI_SEASONS] = { "bare trees", "fresh green leaves and blossom", "lush green trees", "autumn leaves" };

  const char *phase;
  const char *ground;
  const char *light;
  int         wet;
  int         dark;

  phase = phases[scene->phase];

  //there is no golden light under a gray sky
  if( ( scene->phase == AI_PHASE_SUNSET ) && ( scene->kind <= AI_KIND_CLOUDY ) )
  {
    phase = "at golden hour";
  }

  wet   = ( scene->kind >= AI_KIND_DRIZZLE ) && ( scene->kind <= AI_KIND_SLEET );
  dark  = ( scene->phase == AI_PHASE_NIGHT ) || ( scene->phase == AI_PHASE_DAWN ) || ( scene->phase == AI_PHASE_DUSK );

  ground = "";
  if( scene->kind == AI_KIND_SNOW )
  {
    ground = ", snow covered ground";
  }
  else if( wet )
  {
    ground = scene->setting ? ", wet street with reflections" : ", wet grass";
  }

  light = "";
  if( dark && scene->setting )
  {
    light = ( scene->setting == 1 ) ? ", glowing windows" : ", street lamps";
  }
  else if( ( scene->phase == AI_PHASE_NIGHT ) && ( scene->kind <= AI_KIND_FAIR ) )
  {
    light = ", stars and moonlight";
  }

  snprintf( buf, size, "%s %s in %s, %s, %s%s%s, wide landscape photo, realistic, soft muted colors, no text, no people",
    kinds[scene->kind], phase, seasons[scene->season], settings[scene->setting], plants[scene->season], ground, light );
}

void aiSceneFileName( taiScene *scene, char *buf, size_t size )
{
  static const char *kinds[AI_KINDS]        = { "clear", "fair", "cloudy", "overcast", "drizzle", "rain", "heavyrain", "storm", "sleet", "snow", "fog" };
  static const char *phases[AI_PHASES]      = { "night", "dawn", "morning", "midday", "afternoon", "sunset", "dusk" };
  static const char *seasons[AI_SEASONS]    = { "winter", "spring", "summer", "autumn" };
  static const char *settings[AI_SETTINGS]  = { "nature", "village", "city" };

  snprintf( buf, size, "/ai/%s-%s-%s-%s.jpg", kinds[scene->kind], phases[scene->phase], seasons[scene->season], settings[scene->setting] );
}
