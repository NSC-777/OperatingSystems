// On-disk file system format.
// Both the kernel and user programs use this header file.


#define ROOTINO 1  // root i-number
#define BSIZE 512  // block size

// Disk layout:
// [ boot block | super block | log | inode blocks |
//                                          free bit map | data blocks]
//
// mkfs computes the super block and builds an initial file system. The
// super block describes the disk layout:
struct superblock {
  uint size;         // Size of file system image (blocks)
  uint nblocks;      // Number of data blocks
  uint ninodes;      // Number of inodes.
  uint nlog;         // Number of log blocks
  uint logstart;     // Block number of first log block
  uint inodestart;   // Block number of first inode block
  uint bmapstart;    // Block number of first free map block
};

//Direct 블록 개수 6개
#define NDIRECT 6
//1단계 Indirect 블록이 가리킬 수 있는 데이터 블록 수
#define NINDIRECT (BSIZE / sizeof(uint))
//2단계 Indirect 블록이 가리킬 수 있는 데이터 블록 수
#define NDINDIRECT (NINDIRECT * NINDIRECT)
//3단계 Indirect 블록이 가리킬 수 있는 데이터 블록 수
#define NTINDIRECT (NINDIRECT * NINDIRECT * NINDIRECT)
//최대 데이터 블록 수
//Direct 블록 6개, 1단계 Indirect 블록 4개, 2단계 Indirect 블록 2개, 3단계 Indirect 블록 1개
#define MAXFILE (NDIRECT + 4 * NINDIRECT + 2 * NDINDIRECT + NTINDIRECT)

// On-disk inode structure
struct dinode {
  short type;           // File type
  short major;          // Major device number (T_DEV only)
  short minor;          // Minor device number (T_DEV only)
  short nlink;          // Number of links to inode in file system
  uint size;            // Size of file (bytes)
  uint addrs[NDIRECT+7];   //데이터 블록 주소 (6+4+2+1개)
};

// Inodes per block.
#define IPB           (BSIZE / sizeof(struct dinode))

// Block containing inode i
#define IBLOCK(i, sb)     ((i) / IPB + sb.inodestart)

// Bitmap bits per block
#define BPB           (BSIZE*8)

// Block of free map containing bit for block b
#define BBLOCK(b, sb) (b/BPB + sb.bmapstart)

// Directory is a file containing a sequence of dirent structures.
#define DIRSIZ 14

struct dirent {
  ushort inum;
  char name[DIRSIZ];
};
