#include "1sp_flic_decode.h"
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

// Decode into caller-owned asset/palette scratch, never a bound visual target.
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
      try {
      ff.read((char*)buf,payload);
      switch (chunk.type)
      {
        case DELTA_FLC:
          ff_flic::decode_delta_flc(buf,payload,frame_buffer,flic_desc.x_size,flic_desc.y_size);
          break;
        case PSTAMP:
          break;
        case COLOR_256:
          ff_flic::decode_palette(buf,payload,palette,true);
          break;
        case COLOR_64:
          ff_flic::decode_palette(buf,payload,palette,false);
          break;
        case DELTA_FLI:
          ff_flic::decode_delta_fli(buf,payload,frame_buffer,flic_desc.x_size,flic_desc.y_size);
          break;
        case BLACK:
          memset(frame_buffer, 0, flic_desc.x_size*flic_desc.y_size);
          break;
        case BYTE_RUN:
          ff_flic::decode_brun(buf,payload,frame_buffer,flic_desc.x_size,flic_desc.y_size);
          break;
        case LITERAL:
          memcpy(frame_buffer, buf, flic_desc.x_size*flic_desc.y_size);
          break;
      }
      } catch(const std::runtime_error&) {
        Heap::free(buf,FILE_LINE);
        FAILURE("invalid compressed FLC packet");
      } catch(...) {
        Heap::free(buf,FILE_LINE);
        throw;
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