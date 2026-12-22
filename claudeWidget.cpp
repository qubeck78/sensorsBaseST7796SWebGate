#include "claudeWidget.h"
#include "ESPDateTime.h"

extern tgfBitmap  screen;
extern tgfBitmap  bg1;
extern tgfFont    font14seg16;

//pc sends data every 30 seconds
#define CLAUDE_STALE_MILLIS   90000

#define CLAUDE_CLIP_WASH      5
#define CLAUDE_CLIPS          6

//neko.gfa on sd card is made by pc widget: ClaudeWidget.exe --export-frames neko.gfa --character Neko
//file layout is described in FrameExport.cs
typedef struct _tclaudeCatHeader
{
  char      magic[4];
  uint16_t  version;
  uint16_t  width;
  uint16_t  height;
  uint16_t  frames;
  uint16_t  clips;
  uint16_t  reserved;

}tclaudeCatHeader;

typedef struct _tclaudeCatClip
{
  uint16_t  first;
  uint16_t  count;
  uint16_t  frameMillis;
  uint16_t  reserved;

}tclaudeCatClip;

#define CLAUDE_CAT_PIXELS       ( CLAUDE_CAT_WIDTH * CLAUDE_CAT_HEIGHT )
#define CLAUDE_CAT_FRAME_SIZE   ( CLAUDE_CAT_PIXELS * 2 + CLAUDE_CAT_PIXELS / 2 )

static tclaudeCatClip   catClips[CLAUDE_CLIPS];
static uchar           *catFrames = NULL;

static int              catClip   = CLAUDE_MOOD_ASLEEP;
static int              catFrame  = 0;
static int              catLoops  = 0;
static unsigned long    catFrameMillis = 0;

static int              usageReceived = 0;
static unsigned long    usageMillis   = 0;
static int              usageMood     = CLAUDE_MOOD_ASLEEP;
static float            usagePercent[2] = { -1, -1 };
static time_t           usageReset[2]   = { 0, 0 };


int claudeInit()
{
  tosFile           in;
  tclaudeCatHeader  header;
  ulong             size;
  ulong             nbr;
  int               i;
  int               rv;

  if( osFOpen( &in, (char*)"/neko.gfa", OS_FILE_READ ) )
  {
    return 1;
  }

  rv = 0;

  osFRead( &in, (uchar*)&header, sizeof( header ), &nbr );

  if( ( nbr != sizeof( header ) ) || memcmp( header.magic, "NEKO", 4 ) || ( header.version != 1 ) ||
      ( header.width != CLAUDE_CAT_WIDTH ) || ( header.height != CLAUDE_CAT_HEIGHT ) || ( header.clips != CLAUDE_CLIPS ) )
  {
    rv = 2;
  }

  if( !rv )
  {
    osFRead( &in, (uchar*)catClips, sizeof( catClips ), &nbr );

    if( nbr != sizeof( catClips ) )
    {
      rv = 2;
    }

    for( i = 0; i < CLAUDE_CLIPS; i++ )
    {
      if( ( catClips[i].count == 0 ) || ( catClips[i].first + catClips[i].count > header.frames ) )
      {
        rv = 2;
      }
    }
  }

  if( !rv )
  {
    size      = (ulong)header.frames * CLAUDE_CAT_FRAME_SIZE;
    catFrames = (uchar*)osAlloc( size );

    if( !catFrames )
    {
      rv = 3;
    }
    else
    {
      osFRead( &in, catFrames, size, &nbr );

      if( nbr != size )
      {
        osFree( catFrames );
        catFrames = NULL;
        rv = 2;
      }
    }
  }

  osFClose( &in );

  return rv;
}

int claudeMoodFromName( const char *name )
{
  static const char *names[] = { "idle", "working", "attention", "done", "asleep" };
  int i;

  for( i = 0; i < 5; i++ )
  {
    if( !strcmp( name, names[i] ) )
    {
      return i;
    }
  }

  return -1;
}

void claudeSetUsage( int mood, float percent5h, time_t reset5h, float percent7d, time_t reset7d )
{
  usageMood       = mood;
  usagePercent[0] = percent5h;
  usageReset[0]   = reset5h;
  usagePercent[1] = percent7d;
  usageReset[1]   = reset7d;
  usageMillis     = millis();
  usageReceived   = 1;
}

int claudeIsStale()
{
  return !usageReceived || ( millis() - usageMillis > CLAUDE_STALE_MILLIS );
}

static void drawText( short x, short y, char *text, ushort color )
{
  font14seg16.charColor = gfColor( 32, 32, 32 );
  gfPutString( &screen, &font14seg16, x + 2, y + 2, text );
  gfPutString( &screen, &font14seg16, x - 2, y - 2, text );

  font14seg16.charColor = color;
  gfPutString( &screen, &font14seg16, x, y, text );
}

static int textWidth( char *text )
{
  int width = 0;

  while( *text )
  {
    width += font14seg16.charWidths[ (uchar)*text++ - font14seg16.firstChar ];
  }

  return width;
}

//bar with rounded ends, height 12
static void drawBar( short x, short y, short width, ushort color, uchar alpha )
{
  static const uchar inset[12] = { 4, 2, 1, 1, 0, 0, 0, 0, 1, 1, 2, 4 };
  short cx;
  short cy;

  for( cy = 0; cy < 12; cy++ )
  {
    for( cx = inset[cy]; cx < width - inset[cy]; cx++ )
    {
      gfPlotA( &screen, x + cx, y + cy, color, alpha );
    }
  }
}

static void drawRow( short y, const char *label, float percent, time_t resetTime, int stale )
{
  char    buf[32];
  ushort  textColor;
  ushort  barColor;
  long    left;
  short   width;

  textColor = stale ? gfColor( 160, 160, 160 ) : gfColor( 255, 255, 255 );

  strcpy( buf, label );
  drawText( 92, y, buf, textColor );

  drawBar( 134, y + 4, 160, gfColor( 16, 16, 24 ), 160 );

  if( percent < 0 )
  {
    strcpy( buf, "--" );
    drawText( 372 - textWidth( buf ), y, buf, textColor );
    return;
  }

  left = (long)( resetTime - DateTime.now() );

  //old percentage does not apply after reset
  if( resetTime && ( left <= 0 ) )
  {
    percent = 0;
  }

  barColor = gfColor( 165, 107, 224 );

  if( percent >= 80 )
  {
    barColor = gfColor( 255, 181, 46 );
  }
  if( percent >= 95 )
  {
    barColor = gfColor( 255, 90, 95 );
  }

  if( percent > 0 )
  {
    width = 160 * ( percent > 100 ? 100 : percent ) / 100;
    drawBar( 134, y + 4, width < 12 ? 12 : width, barColor, stale ? 128 : 255 );
  }

  sprintf( buf, "%.0f%%", percent );
  drawText( 372 - textWidth( buf ), y, buf, ( !stale && ( percent >= 80 ) ) ? barColor : textColor );

  if( !resetTime )
  {
    return;
  }

  if( left <= 0 )
  {
    strcpy( buf, "reset" );
  }
  else if( left >= 86400 )
  {
    sprintf( buf, "%ldd %ldh", left / 86400, ( left % 86400 ) / 3600 );
  }
  else if( left >= 3600 )
  {
    sprintf( buf, "%ldh %02ldm", left / 3600, ( left % 3600 ) / 60 );
  }
  else
  {
    sprintf( buf, "%ldm", ( left + 59 ) / 60 );
  }

  drawText( 384, y, buf, textColor );
}

static void drawCat()
{
  uint16_t *src;
  uchar    *alphas;
  ushort   *dest;
  int       x;
  int       y;
  int       i;
  uint32_t  a;
  uint32_t  s;
  uint32_t  d;
  uint32_t  r;
  uint32_t  g;
  uint32_t  b;

  if( !catFrames )
  {
    return;
  }

  src     = (uint16_t*)( catFrames + ( catClips[catClip].first + catFrame ) * CLAUDE_CAT_FRAME_SIZE );
  alphas  = (uchar*)( src + CLAUDE_CAT_PIXELS );
  i       = 0;

  for( y = 0; y < CLAUDE_CAT_HEIGHT; y++ )
  {
    dest = &( (ushort*)screen.buffer )[ ( CLAUDE_CAT_Y + y ) * screen.width + CLAUDE_CAT_X ];

    for( x = 0; x < CLAUDE_CAT_WIDTH; x++, i++, dest++ )
    {
      a = ( i & 1 ) ? ( alphas[i >> 1] >> 4 ) : ( alphas[i >> 1] & 15 );

      if( a == 15 )
      {
        *dest = src[i];
      }
      else if( a )
      {
        s = src[i];
        d = *dest;

        r = ( ( s >> 11 ) * a + ( d >> 11 ) * ( 15 - a ) ) / 15;
        g = ( ( ( s >> 5 ) & 63 ) * a + ( ( d >> 5 ) & 63 ) * ( 15 - a ) ) / 15;
        b = ( ( s & 31 ) * a + ( d & 31 ) * ( 15 - a ) ) / 15;

        *dest = ( r << 11 ) | ( g << 5 ) | b;
      }
    }
  }
}

int claudeDrawStrip()
{
  int stale;

  stale = claudeIsStale();

  drawRow( 224, "5h", usagePercent[0], usageReset[0], stale );
  drawRow( 258, "7d", usagePercent[1], usageReset[1], stale );
  drawCat();

  return 0;
}

int claudeAnimateCat()
{
  int           mood;
  int           shownMood;
  unsigned long now;

  if( !catFrames || !bg1.buffer )
  {
    return 0;
  }

  now       = millis();
  mood      = claudeIsStale() ? CLAUDE_MOOD_ASLEEP : usageMood;
  shownMood = ( catClip == CLAUDE_CLIP_WASH ) ? CLAUDE_MOOD_IDLE : catClip;

  if( mood != shownMood )
  {
    catClip   = mood;
    catFrame  = 0;
    catLoops  = 0;
  }
  else
  {
    if( now - catFrameMillis < catClips[catClip].frameMillis )
    {
      return 0;
    }

    catFrame++;

    if( catFrame >= catClips[catClip].count )
    {
      catFrame = 0;
      catLoops++;

      //idle cat washes a paw for 3 seconds every 3 tail swings
      if( ( catClip == CLAUDE_MOOD_IDLE ) && ( catLoops >= 3 ) )
      {
        catClip   = CLAUDE_CLIP_WASH;
        catLoops  = 0;
      }
      else if( ( catClip == CLAUDE_CLIP_WASH ) && ( catLoops >= 4 ) )
      {
        catClip   = CLAUDE_MOOD_IDLE;
        catLoops  = 0;
      }
    }
  }

  catFrameMillis = now;

  gfBlitBitmapRect( &screen, &bg1, CLAUDE_CAT_X, CLAUDE_CAT_Y, CLAUDE_CAT_X, CLAUDE_CAT_Y, CLAUDE_CAT_WIDTH, CLAUDE_CAT_HEIGHT );
  drawCat();

  return 1;
}
