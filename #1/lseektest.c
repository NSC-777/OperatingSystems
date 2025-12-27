#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"

//파일을 열고 내용을 출력
void printfile(char* filename)
{
  int fd; //파일 디스크립터
  char buffer[1024]; //버퍼

  //파일을 열고
  if((fd = open(filename, O_RDONLY)) < 0)
  {
    printf(1, "ERORR : %s open failed\n", filename);
    return;
  }

  //모든 내용을 버퍼 크기만큼 읽으며 표준 출력
  while(read(fd, buffer, sizeof(buffer)) > 0)
    printf(1, "%s", buffer);

  printf(1, "\n");

  //파일 닫기
  close(fd);
}

//파일을 열고 offset만큼 이동 후 write 수행
void modifyfile(char* filename, char* str, int offset)
{
  int fd; //파일 디스크립터

  //읽고 쓸 수 있게 파일 오픈
  if((fd = open(filename, O_RDWR)) < 0)
  {
    printf(1, "ERORR : %s open failed\n", filename);
    exit();
  }

  //offset 이동
  if(lseek(fd, offset, SEEK_SET) < 0)
  {
    printf(1, "ERORR : lseek failed\n");
    close(fd);
    exit();
  }

  //그 위치에서 write
  int len = strlen(str); //write할 문자열 길이
  if(write(fd, str, len) != len)
  {
    printf(1, "ERORR : write failed\n");
    close(fd);
    exit();
  }

  //파일 닫기
  close(fd);
}

int main(int argc, char *argv[])
{
  int fd; //파일디스크립터
  int offset; //오프셋
  char* filename; //파일이름
  char* str; //write할 문자열
  
  //인자 개수 확인
  if(argc < 4)
  {
    printf(1, "usage : lseektest <filename> <offset> <string>\n");
    exit();
  }

  //인자로 받아온 정보들 저장
  filename = argv[1];
  offset = atoi(argv[2]);
  str = argv[3];

  //변경 전 파일 내용 출력
  printf(1, "Before : ");
  printfile(filename);
  
  //파일을 열고 offset만큼 이동 후 write 수행
  modifyfile(filename, str, offset);

  //변경 후 파일 내용 출력
  printf(1, "After : ");
  printfile(filename);

  exit();
}

