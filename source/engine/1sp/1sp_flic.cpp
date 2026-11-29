#include "1sp_hdrs.h"

#pragma pack (push,flic_cpp)
#pragma pack (1)
// Flic Header
struct
{
  int                 size;     // Size of flic including this header.
  unsigned short int  type;     // Either FLI_TYPE or FLC_TYPE below.
  unsigned short int  frames;   // Number of frames in flic.
  unsigned short int  width;    // Flic width in pixels.
  unsigned short int  height;   // Flic height in pixels.
  unsigned short int  depth;    // Bits per pixel.  (Always 8 now.)
  unsigned short int  flags;    // FLI_FINISHED | FLI_LOOPED ideally.
  int                 speed;    // Delay between frames.
  short int           reserved1; // Set to zero.
  unsigned            created;  // Date of flic creation. (FLC only.)
  unsigned            creator;  // Serial # of flic creator. (FLC only.)
  unsigned            updated;  // Date of flic update. (FLC only.)
  unsigned            updater;  // Serial # of flic updater. (FLC only.)
  unsigned short int  aspect_dx;  // Width of square rectangle. (FLC only.)
  unsigned short int  aspect_dy;  // Height of square rectangle. (FLC only.)
  char                reserved2 [38]; // Set to zero.
  int                 oframe1;  // Offset to frame 1. (FLC only.)
  int                 oframe2;  // Offset to frame 2. (FLC only.)
  char                reserved3 [40]; // Set to zero.
}
static header;

// Values for FlicHead.type

#define FLI_TYPE 0xAF11  // 320x200 .FLI type ID
#define FLC_TYPE 0xAF12  // Variable rez .FLC type ID

// Optional Prefix Header
struct
{
  int                 size;    // Size of prefix including header.
  unsigned short int  type;    // Always PREFIX_TYPE.
  short int           chunks;  // Number of subchunks in prefix.
  char                reserved [8]; // Always 0.
}
static prefix;

// Value for PrefixHead.type

#define PREFIX_TYPE  0xF100

// Frame Header
struct
{
  int             size;   // Size of frame including header.
  unsigned short  type;   // Always FRAME_TYPE
  short int       chunks; // Number of chunks in frame.
  char            reserved [8]; // Always 0.
}
static frame;

// Value for FrameHead.type

#define FRAME_TYPE 0xF1FA

// Chunk Header
struct
{
  int                 size;  // Size of chunk including header.
  unsigned short int  type;  // Value from ChunkTypes below.
}
static chunk;

enum ChunkTypes
{
  COLOR_256 = 4,  // 256 level color pallette info. (FLC only.)
  DELTA_FLC = 7,  // Word-oriented delta compression. (FLC only.)
  COLOR_64 = 11,  // 64 level color pallette info.
  DELTA_FLI = 12, // Byte-oriented delta compression.
  BLACK = 13,     // whole frame is color 0
  BYTE_RUN = 15,  // Byte run-length compression.
  LITERAL = 16,   // Uncompressed pixels.
  PSTAMP = 18     // "Postage stamp" chunk. (FLC only.)
};

typedef unsigned char byte;
typedef unsigned short int word;
#pragma pack ()

#pragma pack (1)
static File ff;
struct FLIC_DESC flic_desc;

// FLC chunk words may begin at odd byte offsets after packed packets.
// Read little-endian words without alignment or typed-pointer assumptions.
static word read_flic_word(byte *&buf)
{
  const word value=(word)(unsigned(buf[0]) | (unsigned(buf[1])<<8));
  buf+=2;
  return value;
}

// Validate compressed input before reading or writing each packet.
struct FlicReader {
  const byte* p;
  size_t left;
  byte next() {
    if(!left) FAILURE("truncated FLC packet");
    --left;
    return *p++;
  }
  word next_word() {
    const unsigned lo=next();
    return word(lo | (unsigned(next())<<8));
  }
};

static void decode_palette(byte* buf,size_t size,void* palette,bool full)
{
  FlicReader in{buf,size};
  byte* pal=(byte*)palette;
  unsigned pos=0;
  const unsigned packets=in.next_word();
  for(unsigned i=0;i<packets;++i) {
    pos+=in.next();
    unsigned count=in.next();
    if(!count) count=256;
    if(pos>256 || count>256-pos || in.left<count*3)
      FAILURE("invalid FLC palette packet");
    for(unsigned j=0;j<count*3;++j) {
      const byte value=in.next();
      pal[pos*3+j]=full?byte(value>>2):value;
    }
    pos+=count;
  }
}

static void decode_brun(byte* buf,size_t size,void* screen,unsigned row_cnt)
{
  FlicReader in{buf,size};
  const unsigned width=flic_desc.x_size;
  for(unsigned row=0;row<row_cnt;++row) {
    byte* dst=(byte*)screen+size_t(row)*width;
    in.next(); // original decoder uses row width, not packet count
    unsigned x=0;
    while(x<width) {
      const unsigned len=in.next();
      const unsigned count=len&128?256-len:len;
      if(count>width-x) FAILURE("FLC BRUN exceeds row");
      if(len&128) {
        for(unsigned i=0;i<count;++i) dst[x++]=in.next();
      } else {
        const byte color=in.next();
        for(unsigned i=0;i<count;++i) dst[x++]=color;
      }
    }
  }
}

static void decode_delta_fli(byte* buf,size_t size,void* screen)
{
  FlicReader in{buf,size};
  const unsigned width=flic_desc.x_size,height=flic_desc.y_size;
  const unsigned first=in.next_word(),rows=in.next_word();
  if(first>height || rows>height-first) FAILURE("FLI delta exceeds height");
  for(unsigned row=0;row<rows;++row) {
    byte* dst=(byte*)screen+size_t(first+row)*width;
    unsigned x=0;
    const unsigned packets=in.next();
    for(unsigned j=0;j<packets;++j) {
      x+=in.next();
      const unsigned len=in.next();
      const unsigned count=len&128?256-len:len;
      if(x>width || count>width-x) FAILURE("FLI delta exceeds row");
      if(len&128) {
        const byte color=in.next();
        for(unsigned i=0;i<count;++i) dst[x++]=color;
      } else {
        for(unsigned i=0;i<count;++i) dst[x++]=in.next();
      }
    }
  }
}

static void decode_delta_flc (byte *data, void *screen)
{
  int xorg=0;
  int yorg=0;
  int width=flic_desc.x_size;
  int x,y;
  short int lp_count;
  short int opcount;
  short int psize;
  byte *packet;
  int lastx;

  byte *scr;

  scr=(byte *)screen;
  lastx=xorg+width-1;
  packet=data;
  lp_count=(short int)read_flic_word(packet);
  y=yorg;

  goto LPACK;

SKIPLINES:      /* Advance over some lines. */
  y-=opcount;

LPACK:          // do next line
  if ((opcount=(short int)read_flic_word(packet))>=0) goto DO_SS2OPS;

  if (((unsigned short int)opcount)&0x4000) goto SKIPLINES; // skip lines

  *(scr+y*width+lastx)=(byte)opcount;

  if ((opcount=(short int)read_flic_word(packet))==0)
  {
    ++y;
    if (--lp_count>0) goto LPACK;
    goto LEAVEPROC;
  }

DO_SS2OPS:
  x=xorg;

PPACK:                          /* do next packet */
  x+=*packet++;

  signed char sc;
  sc=(signed char)*packet++;
  psize=(short int)sc;

  if ((psize=(short)(psize+psize))>=0)
  {
    byte *p, *s;
    p=packet;
    s=scr+y*width+x;
    for (int cntr=psize; cntr>0; cntr--)
      *s++=*p++;

    x+=psize;
    packet+=psize;

    if (--opcount!=0) goto PPACK;
    ++y;
    if (--lp_count>0) goto LPACK;
  }
  else
  {
    psize=(short)-psize;

    // FLC word runs can start on odd byte offsets in both buffers.
    const byte* p=packet;
    byte* s=scr+y*width+x;
    for (int cntr=psize>>1; cntr>0; cntr--) {
      memcpy(s,p,2);
      s+=2;
    }

    packet+=2;
    x+=psize;

    if (--opcount!=0) goto PPACK;
    ++y;
    if (--lp_count>0) goto LPACK;
  }

LEAVEPROC:
  return;
}


void open_flic (char *name)
{
  try
  {
    ff.open(name);
    ff.read((char*)&header, sizeof (header));
    if (!((header.type==FLI_TYPE)||(header.type==FLC_TYPE)))
      FAILURE ("bad FLC (FLI) header [open_flic]");
    flic_desc.type=header.type;
    flic_desc.x_size=header.width;
    flic_desc.y_size=header.height;
    flic_desc.frames=header.frames;
    if (header.type==FLC_TYPE)
    {
      ff.close();
      ff.open(name);
      ff.ignore(header.oframe1);
    }
  }
  catch (Failure)
  {
    FAILURE ("error opening FLC (FLI) file [open_flic]");
  }
}

void get_frame (void *frame_buffer, void *palette)
{
  byte *buf;

  try
  {
    ff.read((char*)&frame, sizeof (frame));
    if (frame.type!=FRAME_TYPE)
      FAILURE ("bad frame header [get_frame]");
    for (int cnt=1; cnt<=frame.chunks; cnt++)
    {
      ff.read((char*)&chunk, sizeof (chunk));
      if(chunk.size<int(sizeof(chunk)))
        FAILURE("invalid FLC chunk size");
      // Preserve the original special-case literal read length, including
      // its two extra bytes, but allocate exactly as many bytes as we read.
      const int payload=(frame.chunks==1 && chunk.type==LITERAL)?
        chunk.size-4:chunk.size-int(sizeof(chunk));
      if(chunk.type==LITERAL &&
         (flic_desc.x_size<=0 || flic_desc.y_size<=0 ||
          (unsigned long long)flic_desc.x_size*flic_desc.y_size>(unsigned)payload))
        FAILURE("truncated FLC literal frame");
      buf=(byte*)Heap::alloc(payload,"[spr] tmp flic buf");
      ff.read((char*)buf,payload);
      switch (chunk.type)
      {
        case DELTA_FLC:
          decode_delta_flc (buf, frame_buffer);
          break;
        case PSTAMP:
          break;
        case COLOR_256:
          decode_palette(buf,payload,palette,true);
          break;
        case COLOR_64:
          decode_palette(buf,payload,palette,false);
          break;
        case DELTA_FLI:
          decode_delta_fli(buf,payload,frame_buffer);
          break;
        case BLACK:
          memset(frame_buffer, 0, flic_desc.x_size*flic_desc.y_size);
          break;
        case BYTE_RUN:
          decode_brun(buf,payload,frame_buffer,flic_desc.y_size);
          break;
        case LITERAL:
          memcpy(frame_buffer, buf, flic_desc.x_size*flic_desc.y_size);
          break;
      }
      Heap::free (buf,FILE_LINE);
    }
  }
  catch (Failure)
  {
    FAILURE ("error processing frame [get_frame]");
  }
}

void close_flic (void)
{
  ff.close();
}

#pragma pack (pop,flic_cpp)