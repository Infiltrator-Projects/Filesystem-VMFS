/* SPDX-License-Identifier: GPL-3.0-or-later
 * VMFS3, one isolated LVM extent. Field references: glandium/vmfs-tools
 * 4ab76ef5b074 and its captured VMFS3 test.img. This profile uses 512-byte
 * metadata headers, 2 KiB descriptors, flat 140-byte directory records
 * and 32-bit direct pointers. VMFS5 also carries a device extent table and 8 KiB subblock geometry.
 */
enum { MB=1048576, FDC=4, FBB=6, ROOT=5, FIRST=9, HEAD=65536, ITEMS=32,
       SYS=6, FILES=ITEMS-SYS-1, MAX_BLOCKS=1792, NAME_LIMIT=128,
       LEGACY_SIZE=(2+SYS-1+20)*DIR_RECORD, ROOT_SIZE=(2+SYS-1+FILES)*DIR_RECORD };
typedef struct {
    unsigned slot,generation,size,stamp,len,count;
    char name[NAME_LIMIT+1];
    unsigned at[PTR_COUNT];
} File;
typedef struct {
    unsigned total,created,root_bytes,slots;
    uint8_t volume[16],lvm[16],uuid[16],label[28];
    File file[FILES];
} State;
typedef struct {uint8_t fd[ITEMS],block[MAX_BLOCKS];} Ownership;
static void copy(void *d,const void *s,size_t n){uint8_t *p=d;const uint8_t *q=s;while(n--)*p++=*q++;}
static void p16(uint8_t *p,unsigned x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static void p32(uint8_t *p,unsigned x){p16(p,x);p16(p+2,x>>16);}
static void p64(uint8_t *p,uint64_t x){p32(p,(unsigned)x);p32(p+4,(unsigned)(x>>32));}
static void *reserve(const Volume *v,size_t n){return v->h->allocate(v->h->context,n);}
static void release(const Volume *v,void *p){if(p)v->h->release(v->h->context,p);}
static unsigned now(const Volume *v)
{return v->h->realtime_ns?(unsigned)(v->h->realtime_ns(v->h->context)/1000000000u):0;}
static int barrier(const Volume *v){return v->h->flush(v->h->context)?IFS_FS_IO_ERROR:0;}
static unsigned blocks(unsigned n){return n?(n-1)/MB+1:0;}
static uint64_t data_at(unsigned b){return DATA+(uint64_t)b*MB;}
static uint64_t inode_at(unsigned slot){return data_at(FDC)+HEAD+STRIDE+(uint64_t)slot*DESCRIPTOR;}
static unsigned fid(unsigned slot){return (slot<<22)|4u;}
static unsigned block_id(unsigned b){return (b<<6)|1u;}
static int geometry(const Volume *v,State *s)
{
    uint64_t bytes=v->h->volume_bytes;
    if(bytes<DATA+SEG||bytes>UINT64_C(2147483648)||bytes%4096)return IFS_FS_UNSUPPORTED;
    zero(s,sizeof(*s));s->root_bytes=ROOT_SIZE;s->slots=FILES;
    s->total=(unsigned)((bytes-DATA)/SEG)*256;
    return 0;
}
static int page_io(const Volume *v,uint64_t at,const uint8_t *page,unsigned n,int verify)
{
    if(v->h->cancelled&&v->h->cancelled(v->h->context))return IFS_FS_BUSY;
    if(!verify){
        int rc=ifs_fs_host_write_bytes_v2(v->h,at,page,n);if(rc)return rc;
    }
    uint8_t check[4096];
    while(n){
        unsigned len=n>sizeof(check)?sizeof(check):n;
        int rc=read_bytes(v->h,at,check,len);if(rc)return rc;
        if(!equal(page,check,len))return verify?IFS_FS_CORRUPT:IFS_FS_IO_ERROR;
        n-=len;at+=len;page+=len;
    }
    return 0;
}
static void uuid_text(uint8_t *p,const uint8_t *id)
{
    const char *hex="0123456789abcdef";
    for(unsigned j=0;j<16;j++){
        if(j==4||j==8||j==10)*p++='-';
        unsigned k=j<8?(j^3):j<10?(j^1):j;
        *p++=(uint8_t)hex[id[k]>>4];*p++=(uint8_t)hex[id[k]&15];
    }
}
static void volume_header(const Volume *v,const State *s,uint8_t *p)
{
    zero(p,512);p32(p,0xc001d00du);p32(p+4,v->version);
    if(v->version==5u){
        const unsigned count=s->total/256u;
        p32(p+8,21u);p32(p+90,512u);p64(p+94,v->h->volume_bytes);
        p32(p+102,1u);p32(p+106,count);p32(p+110,count-1u);
        p64(p+114,1u);p64(p+122,DATA);copy(p+130,s->volume,16);
        p64(p+146,(uint64_t)s->created*1000000u);p64(p+154,(uint64_t)s->created*1000000u);
        p32(p+190,1u);return;
    }
    copy(p+18,s->label,sizeof(s->label));p32(p+95,(unsigned)(v->h->volume_bytes/256));
    copy(p+130,s->volume,16);
}
static void lvm_header(const State *s,uint8_t *p)
{
    zero(p,4096);p64(p,(uint64_t)s->total*MB);p64(p+8,s->total/256+1);p32(p+16,1);p32(p+100,1);
    uuid_text(p+20,s->lvm);copy(p+84,s->lvm,16);
    p64(p+104,(uint64_t)s->created*1000000u);p32(p+116,s->total/256);p32(p+128,s->total/256-1);
    p64(p+136,(uint64_t)s->created*1000000u);p32(p+144,1);
}
static void fs_header(const Volume *v,const State *s,uint8_t *p)
{
    zero(p,4096);p32(p,0x2fabf15eu);p32(p+4,4);p[8]=31;p32(p+25,2);p32(p+173,1);p32(p+193,1);copy(p+9,s->uuid,16);
    copy(p+29,s->label,sizeof(s->label));p32(p+157,512);p64(p+161,MB);
    p32(p+169,s->created);copy(p+177,s->lvm,16);
    p32(p+209,HEAD);p32(p+213,1);p32(p+217,65536);
    if(v->version==5u){
        p32(p+4,14u);p[8]=81u;p32(p+25,6u);p32(p+217,8192u);
    }
}
static void catalogue_header(uint8_t *p,unsigned n,unsigned head,unsigned bytes,unsigned total)
{
    zero(p,512);p32(p,n);p32(p+4,1);p32(p+8,head);p32(p+12,bytes);
    p32(p+16,STRIDE+n*bytes);p32(p+20,total);p32(p+24,1);
}
static void bitmap(uint8_t *p,uint64_t at,unsigned magic,unsigned n,const uint8_t *taken)
{
    zero(p,STRIDE);p32(p,magic);p64(p+4,at-DATA);
    uint8_t *d=p+MDH;p32(d+4,n);unsigned free=0;
    for(unsigned i=0;i<n;i++)if(!taken||!taken[i]){
        if(!free)p32(d+12,i);
        d[16+i/8]|=(uint8_t)(1u<<(i%8));free++;
    }
    p32(d+8,free);
}
static int owners(const State *s,Ownership *o)
{
    zero(o,sizeof(*o));
    for(unsigned k=0;k<FIRST;k++)o->block[k]=1;
    for(unsigned i=0;i<SYS;i++)o->fd[i]=1;
    for(unsigned i=0;i<FILES;i++){
        const File *f=s->file+i;if(!f->len)continue;
        if(f->slot<SYS||f->slot>=ITEMS||o->fd[f->slot]||
           f->count!=blocks(f->size)||f->count>PTR_COUNT)return IFS_FS_CORRUPT;
        o->fd[f->slot]=1;
        for(unsigned j=0;j<f->count;j++){
            unsigned b=f->at[j];if(b<FIRST||b>=s->total||o->block[b])return IFS_FS_CORRUPT;
            o->block[b]=1;
        }
    }
    return 0;
}
static void make_descriptor(const File *f,unsigned type,uint8_t *p)
{
    zero(p,DESCRIPTOR);p32(p,0x10c00001u);p64(p+4,inode_at(f->slot)-DATA);
    uint8_t *d=p+MDH;
    p32(d,fid(f->slot));p32(d+4,f->generation);p32(d+8,type==2?2:1);p32(d+12,type);
    p64(d+20,f->size);p64(d+28,MB);p64(d+36,f->count);
    p32(d+44,f->stamp);p32(d+48,f->stamp);p32(d+52,f->stamp);
    p32(d+64,type==2?0755:0644);p32(d+68,1);
    for(unsigned j=0;j<f->count;j++)p32(p+PTR_OFFSET+4*j,block_id(f->at[j]));
}
static void system_file(const State *s,unsigned i,File *f)
{
    const char *name=i==0?".":i==1?".fbb.sf":i==2?".fdc.sf":i==3?".pbc.sf":i==4?".sbc.sf":".vh.sf";
    zero(f,sizeof(*f));f->slot=i;f->generation=1;f->stamp=s->created;f->count=1;
    f->size=i?MB:s->root_bytes;f->at[0]=i==0?ROOT:i==1?FBB:i==2?FDC:4+i;
    if(i==5){
        f->size=4*MB;f->count=4;
        for(unsigned j=0;j<4;j++)f->at[j]=j;
    }
    while(name[f->len]){f->name[f->len]=name[f->len];f->len++;}
}
static unsigned record_offset(unsigned index)
{return (index+2)*DIR_RECORD;}
static void dir_record(uint8_t *p,const File *f,unsigned type)
{
    zero(p,DIR_RECORD);
    if(!f->len)return;
    p32(p,type);p32(p+4,fid(f->slot));p32(p+8,f->generation);copy(p+DIR_NAME,f->name,f->len);
}
static void make_directory(const State *s,uint8_t *p)
{
    zero(p,s->root_bytes);
    File f;system_file(s,0,&f);dir_record(p,&f,2);
    f.name[1]='.';f.len=2;dir_record(p+DIR_RECORD,&f,2);
    for(unsigned i=1;i<SYS;i++){
        system_file(s,i,&f);dir_record(p+record_offset(i-1),&f,5);
    }
    for(unsigned i=0;i<s->slots;i++)dir_record(p+record_offset(SYS-1+i),s->file+i,3);
}
