/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <infiltratr/filesystem_module_v2.h>
#include "../Libraries/tests/filesystem_reader_lifetime.h"
#include <assert.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define SIZE (301989888u)
static uint8_t *image;
struct context{int fd,fail;uint32_t sector,allocs;uint64_t bytes;};
static int rd(void *p,uint64_t off,void *out,uint32_t n){
 struct context *c=p;assert(n&&n<=4096u&&!(off%c->sector)&&!(n%c->sector)&&off<=c->bytes&&n<=c->bytes-off);
 if(c->fail)return -1;
 if(c->fd>=0){
  if(pread(c->fd,out,n,(off_t)off)!=(ssize_t)n)return -1;
  if(getenv("VMFS_TRACE")){
   const uint8_t*p=out;
   fprintf(stderr,"read %llu +%u:",(unsigned long long)off,n);
   for(unsigned i=0;i<n&&i<96u;i++)fprintf(stderr," %02x",p[i]);
   fputc('\n',stderr);
  }
  return 0;
 }
 memcpy(out,image+off,n);return 0;
}
static void *allocate(void *p,size_t n){struct context*c=p;void *m=malloc(n);if(m)c->allocs++;return m;}
static void release(void *p,void *m){struct context*c=p;assert(m&&c->allocs);c->allocs--;free(m);}
static inline void put16(uint8_t*p,uint32_t n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static inline void put32(uint8_t*p,uint32_t n){put16(p,n);put16(p+2,n>>16);}
static inline void put64(uint8_t*p,uint64_t n){put32(p,(uint32_t)n);put32(p+4,(uint32_t)(n>>32));}
static inline uint32_t crc32(uint32_t c,const uint8_t*p,uint32_t n){
 while(n--){c^=*p++;for(unsigned i=0;i<8u;i++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return c;
}


#define VOL 0x100000u
#define DATA 0x1100000u
#define FDC (DATA+0x400000u)
#define HEAD 65536u
#define STRIDE 1024u
#define MDH 512u
#define ROOT (FDC+HEAD+STRIDE*2u)
static void fixture(void){
 uint8_t *p=image+VOL;put32(p,0xc001d00d);put32(p+4,3);put32(p+95,SIZE/256u);p[130]=9;
 p+=0x200u;put64(p,0x10000000u);put64(p+8,2);p[84]=3;put32(p+116,1);put32(p+144,1);
 p=image+DATA+0x200000u;put32(p,0x2fabf15e);p[9]=5;p[177]=3;put64(p+161,0x100000u);put32(p+217,65536);
 p=image+FDC;put32(p,8);put32(p+4,2);put32(p+8,HEAD);put32(p+12,2048u);
 put32(p+16,2u*STRIDE+16u*2048u);put32(p+20,16);put32(p+24,1);
 p=image+FDC+HEAD;put32(p,0x10c00005);put64(p+4,FDC+HEAD-DATA);
 p+=MDH;put32(p+4,8);put32(p+8,7);put32(p+12,1);p[16]=254;
 p=image+ROOT;put32(p,0x10c00001);put64(p+4,ROOT-DATA);
 p+=MDH;put32(p,4);put32(p+8,2);put32(p+12,2);put64(p+20,280);put64(p+28,0x100000);put64(p+36,1);
}
static void corrupt(void){image[FDC+HEAD+MDH+16]|=1;}
static void absent(void){image[VOL]=0;}

#define BLK 0x100000u
#define FBB (DATA+9u*BLK)
#define ROOT_DATA (DATA+10u*BLK)
#define FILE_DATA (DATA+11u*BLK)
static void desc(unsigned item,unsigned type,uint64_t size,unsigned data){
 uint8_t*p=image+ROOT+item*2048u;
 put32(p,0x10c00001);put64(p+4,ROOT+item*2048u-DATA);
 p+=MDH;put32(p,4u+(item<<22));put32(p+4,item+100u);put32(p+8,1);put32(p+12,type);
 put64(p+20,size);put64(p+28,BLK);put64(p+36,1);put32(p+68,1);
 put32(p+(1024u-MDH),(data<<6)|1u);
}
static void dirent(unsigned offset,unsigned item,unsigned type,const char*name){
 uint8_t*p=image+ROOT_DATA+offset;put32(p,type);put32(p+4,4u+(item<<22));put32(p+8,item+100u);memcpy(p+12u,name,strlen(name));
}
static void populated(void){
 fixture();
 uint8_t*p=image+FDC+HEAD+MDH;put32(p+8,4);put32(p+12,4);p[16]=0xf0;
 /* The second descriptor bitmap entry represents the remaining 8
  * free items of the native catalogue. */
 p=image+FDC+HEAD+STRIDE;put32(p,0x10c00005);put64(p+4,FDC+HEAD+STRIDE-DATA);
 p+=MDH;put32(p,1);put32(p+4,8);put32(p+8,8);p[16]=255;
 desc(0,2,700u,10);desc(1,5,BLK,4u);desc(2,5,BLK,9);desc(3,3,5,11);
 dirent(0,0,2,".");dirent(140,0,2,"..");dirent(280,1,5,".fdc.sf");dirent(420,2,5,".fbb.sf");dirent(560,3,3,"hello.txt");
 p=image+FBB;put32(p,256);put32(p+4,1);put32(p+8,512);put32(p+12,0);put32(p+16,STRIDE);put32(p+20,256);put32(p+24,1);
 p+=512;put32(p,0x10c00002);put64(p+4,FBB+512-DATA);p+=MDH;put32(p+4,256);put32(p+8,244);put32(p+12,12);
 memset(p+16,255,32);p[16]=0;p[17]=0xf0;
 memcpy(image+FILE_DATA,"hello",5);
}
static void mount_fixture(const IfsFsCoreOpsV2*core,IfsFsHostRuntimeV2*h,struct context*c){
 memset(image,0,SIZE);populated();
 void*v=NULL;IfsFsVolumeInfoV2 info={.structure_bytes=sizeof(info)};
 assert(core->mount(h,&v,&info)==IFS_FS_ACCESS&&!v);
 h->capabilities|=IFS_FS_HOST_EXCLUSIVE;
 check_reader_lifetime(core, h);
 int rc=core->mount(h,&v,&info);if(rc)fprintf(stderr,"native VMFS fixture mount %d\n",rc);
 assert(rc==0&&v&&info.free_bytes==244ull*BLK);
 char name[129],out[5];IfsFsEntryV2 e={.structure_bytes=sizeof(e),.name=name,.name_capacity=sizeof(name)};
 assert(core->stat(v,"/",&e)==0&&e.type==IFS_FS_ENTRY_DIRECTORY);
 assert(core->stat(v,"/hello.txt",&e)==0&&e.size_bytes==5&&e.type==IFS_FS_ENTRY_FILE);
 assert(core->directory_entry(v,"/",2,&e)==0&&!strcmp(name,"hello.txt"));
 assert(core->read(v,"/hello.txt",0,out,5)==0&&!memcmp(out,"hello",5));
 assert(core->read(v,"/hello.txt",5,out,1)==IFS_FS_INVALID);
 assert(core->unmount(v)==0&&!c->allocs);
 /* Free the actual payload block without changing its stale bytes;
  * a read must refuse, not expose bytes merely because they exist. */
 uint8_t*p=image+FBB+512+MDH;p[17]|=8;put32(p+8,245);put32(p+12,11);
 assert(core->mount(h,&v,&info)==0&&v);
 assert(core->read(v,"/hello.txt",0,out,5)==IFS_FS_CORRUPT);
 assert(core->unmount(v)==0&&!c->allocs);
 p=image+FBB+512+MDH;put32(p+8,244);
 assert(core->mount(h,&v,&info)==IFS_FS_CORRUPT&&!v&&!c->allocs);
 memset(image,0,SIZE);populated();put32(image+VOL+4,5);
 assert(core->mount(h,&v,&info)==IFS_FS_UNSUPPORTED&&!v&&!c->allocs);
 h->capabilities&=~IFS_FS_HOST_EXCLUSIVE;
}

static void expect(const IfsFsCoreOpsV2 *core,IfsFsHostRuntimeV2*h,struct context*c,int want){
 uint32_t v=99;int rc=core->probe(h,&v);
 if(rc!=want)fprintf(stderr,"expected %d got %d at sector %u\n",want,rc,c->sector);
 assert(rc==want&&(!rc?v!=0:v==0)&&!c->allocs);
}
/* The independent VMFS5 capture includes resident records, a nested
 * directory and a direct file ending one byte into its second block. */
static void captured_5(const IfsFsCoreOpsV2 *core,void *v,IfsFsEntryV2 *entry){
 char path[80],expected[32],buf[32];
 assert(core->stat(v,"/small",entry)==0 && entry->size_bytes==5);
 assert(core->read(v,"/small",0,buf,5)==0 && !memcmp(buf,"tiny\n",5));
 assert(core->stat(v,"/big",entry)==0 && entry->size_bytes==1048577u);
 uint8_t chunk[4096];
 for(unsigned j=0;j<256u;j++){
  assert(!core->read(v,"/big",4096u*j,chunk,sizeof(chunk)));
  for(unsigned k=0;k<4096u;k+=16u)assert(!memcmp(chunk+k,"Kusjes van SRT<3",16u));
 }
 assert(!core->read(v,"/big",1048575u,buf,2) && buf[0]=='3' && buf[1]=='\n');
 assert(core->stat(v,"/directory",entry)==0 && entry->type==IFS_FS_ENTRY_DIRECTORY);
 for(unsigned i=1;i<=100u;i++){
  snprintf(path,sizeof(path),"/directory/file%u",i);
  int n=snprintf(expected,sizeof(expected),"File %u\n",i);
  assert(n>0 && (size_t)n<sizeof(buf));
  assert(!core->stat(v,path,entry) && entry->size_bytes==(uint64_t)n);
  assert(!core->read(v,path,0,buf,(uint32_t)n) && !memcmp(buf,expected,(size_t)n));
 }
 assert(core->directory_entry(v,"/directory",100u,entry)==IFS_FS_END);
 puts("VMFS5 independent resident files, 100 nested names and direct data PASS");
}
int main(int argc,char **argv){
 assert(argc==2||argc==3);void *lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);assert(lib);
 IfsFsModuleApiEntryV2 get=(IfsFsModuleApiEntryV2)dlsym(lib,IFS_FS_COMMON_EXPORT_V2);assert(get);
 const IfsFsModuleApiV2*a=get();assert(ifs_fs_api_v2_valid(a,"vmfs"));
 const IfsFsCoreOpsV2*core=(const void*)ifs_fs_group_v2(a,IFS_FS_GROUP_CORE);
 assert(core&&core->mount&&core->read&&core->write&&ifs_fs_group_v2(a,IFS_FS_GROUP_DEFRAG));
 struct context c={.fd=-1,.bytes=SIZE};
 if(argc==3){struct stat st;c.fd=open(argv[2],O_RDONLY);assert(c.fd>=0&&!fstat(c.fd,&st)&&st.st_size>0);c.bytes=(uint64_t)st.st_size;}
 else {image=calloc(1,SIZE);assert(image);}
 IfsFsHostRuntimeV2 h={.abi_version=2,.structure_bytes=sizeof(h),.capabilities=IFS_FS_HOST_READ_ONLY,.volume_bytes=c.bytes,.maximum_transfer_bytes=4096,.context=&c,.read_at=rd,.allocate=allocate,.release=release};
 for(c.sector=512;c.sector<=4096;c.sector*=8){
  /* A captured 512-byte-sector partition can end between 4 KiB boundaries.
   * Do not advertise impossible host geometry. The aligned constructed
   * fixture still exercises both transfer granularities. */
  if(c.bytes%c.sector)continue;
  h.logical_sector_bytes=h.physical_sector_bytes=c.sector;
  if(argc==3){
   expect(core,&h,&c,IFS_FS_OK);void*v=NULL;IfsFsVolumeInfoV2 info={.structure_bytes=sizeof(info)};
   h.capabilities|=IFS_FS_HOST_EXCLUSIVE;int rc=core->mount(&h,&v,&info);
   if(rc)fprintf(stderr,"captured VMFS bounded profile mount: %d\n",rc);
   assert(rc==0&&v&&info.free_bytes>0);
   char name[129];IfsFsEntryV2 e={.structure_bytes=sizeof(e),.name=name,.name_capacity=sizeof(name)};
   assert(core->stat(v,"/",&e)==0&&e.type==IFS_FS_ENTRY_DIRECTORY);
   assert(core->stat(v,"/.fdc.sf",&e)==0&&e.type==IFS_FS_ENTRY_FILE);
   assert(core->write(v,"/.fbb.sf",0,"X",1)==IFS_FS_ACCESS);
   assert(core->stat(v,"/.fbb.sf",&e)==0&&e.type==IFS_FS_ENTRY_FILE);
   if(info.variant==5u) {
    printf("Captured VMFS5 sector %u\n",c.sector);
    captured_5(core,v,&e);
   }
   assert(core->unmount(v)==0&&!c.allocs);h.capabilities&=~IFS_FS_HOST_EXCLUSIVE;continue;
  }
  memset(image,0,SIZE);fixture();expect(core,&h,&c,IFS_FS_OK);
  c.fail=1;expect(core,&h,&c,IFS_FS_IO_ERROR);c.fail=0;
  corrupt();expect(core,&h,&c,IFS_FS_CORRUPT);
  memset(image,0,SIZE);fixture();absent();expect(core,&h,&c,IFS_FS_NOT_FOUND);
  memset(image,0,SIZE);fixture();put32(image+VOL+4,6);expect(core,&h,&c,IFS_FS_UNSUPPORTED);
  memset(image,0,SIZE);fixture();put32(image+VOL+512+144,2);expect(core,&h,&c,IFS_FS_UNSUPPORTED);
  memset(image,0,SIZE);fixture();image[DATA+0x200000+177]^=1;expect(core,&h,&c,IFS_FS_CORRUPT);
  memset(image,0,SIZE);fixture();put32(image+FDC+4,UINT32_MAX);expect(core,&h,&c,IFS_FS_CORRUPT);
  memset(image,0,SIZE);fixture();put32(image+ROOT,0);expect(core,&h,&c,IFS_FS_CORRUPT);
  memset(image,0,SIZE);fixture();put32(image+VOL+4,5);expect(core,&h,&c,IFS_FS_OK);

  mount_fixture(core,&h,&c);
 }
 if(c.fd>=0)assert(!close(c.fd));
 free(image);assert(!dlclose(lib));
 puts("VMFS native recognition, bounded reads and corruption refusal PASS");return 0;
}
