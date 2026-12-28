/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The direct VMFS3/5 layout has 2048 512-byte slots in the fourth MiB. No timeout
 * is treated as a release. An active or unfamiliar owner blocks writes. */
static int offline(Volume *v)
{
    uint8_t page[4096];
    for(unsigned at=0x300000u;at<HB_END;at+=sizeof(page)){
        int rc=logical_read(v,at,page,sizeof(page));if(rc)return rc;
        for(unsigned j=0;j<sizeof(page);j+=512){
            uint8_t *p=page+j;
            if(!nonzero(p,512))continue;
            if(le32(p)!=0xabcdef01u||le64(p+4)!=at+j||nonzero(p+28,16)||le32(p+44))
                return IFS_FS_BUSY;
        }
    }
    return 0;
}
static int legal(const char *p,unsigned n)
{
    if(!n||n>NAME_LIMIT||p[0]=='.')return 0;
    for(unsigned j=0;j<n;j++)if(p[j]<' '||p[j]>126||p[j]=='/'||p[j]==92)return 0;
    return 1;
}
static int write_ownership(const Volume *v,const State *s,const Ownership *o,int verify)
{
    uint8_t page[4096];
    uint64_t fb=data_at(FBB)+HEAD,fd=data_at(FDC)+HEAD;
    bitmap(page,fb,0x10c00002u,s->total,o->block);
    int rc=page_io(v,fb,page,STRIDE,verify);if(rc)return rc;
    bitmap(page,fd,0x10c00005u,ITEMS,o->fd);
    return page_io(v,fd,page,STRIDE,verify);
}
static int system_records(const Volume *v,const State *s,int verify)
{
    uint8_t page[4096];
    lvm_header(s,page);
    int rc=page_io(v,VOL+LVM_OFFSET,page,4096,verify);if(rc)return rc;
    if(v->version==5u){
        /* Single-device LVM5. Each 128-byte entry maps a 256 MiB extent. */
        zero(page,2048u);
        for(unsigned j=0;j<s->total/256u;++j) {
            uint8_t *pe=page+1024u+j*128u;
            page[j/8u]|=(uint8_t)(1u<<(j%8u));
            pe[0]=1u;p32(pe+1,j);p32(pe+5,0u);p64(pe+9,DATA+(uint64_t)j*SEG);
            p64(pe+17,(uint64_t)j*SEG);p64(pe+25,SEG);p32(pe+33,1u);
        }
        rc=page_io(v,PE_BITMAP,page,2048u,verify);if(rc)return rc;
    }
    fs_header(v,s,page);rc=page_io(v,data_at(2),page,4096,verify);if(rc)return rc;
    catalogue_header(page,ITEMS,HEAD,DESCRIPTOR,ITEMS);
    rc=page_io(v,data_at(FDC),page,512,verify);if(rc)return rc;
    catalogue_header(page,s->total,HEAD,0,s->total);
    rc=page_io(v,data_at(FBB),page,512,verify);if(rc)return rc;
    for(unsigned j=0;j<SYS;j++){
        File f;system_file(s,j,&f);make_descriptor(&f,j?5:2,page);
        rc=page_io(v,inode_at(j),page,DESCRIPTOR,verify);if(rc)return rc;
        if(j>=3&&j<=4){
            unsigned bytes=j==4?(v->version==5u?8192u:65536u):4096u;
            unsigned magic=j==3?0x10c00004u:0x10c00003u;
            uint64_t at=data_at(f.at[0]);
            catalogue_header(page,8,HEAD,bytes,8);
            rc=page_io(v,at,page,512,verify);if(rc)return rc;
            bitmap(page,at+HEAD,magic,8,NULL);
            rc=page_io(v,at+HEAD,page,STRIDE,verify);if(rc)return rc;
        }
    }
    return 0;
}
static int decode_regular(Volume *v,const uint8_t *r,File *f)
{
    if(!nonzero(r,DIR_RECORD))return 0;
    unsigned id=le32(r+4);f->slot=id>>22;f->generation=le32(r+8);
    if(le32(r)!=3||f->slot<SYS||f->slot>=ITEMS||fid(f->slot)!=id||!f->generation)
        return IFS_FS_CORRUPT;
    while(f->len<NAME_LIMIT&&r[DIR_NAME+f->len])f->len++;
    if(!legal((const char *)r+DIR_NAME,f->len))return IFS_FS_UNSUPPORTED;
    copy(f->name,r+DIR_NAME,f->len);
    uint8_t raw[DESCRIPTOR];int rc=descriptor(v,id,raw,0);if(rc)return rc;
    uint64_t size=le64(raw+MDH+20);
    if(size>PTR_COUNT*MB)return IFS_FS_UNSUPPORTED;
    f->size=(unsigned)size;f->count=blocks(f->size);f->stamp=le32(raw+MDH+44);
    for(unsigned j=0;j<f->count;j++){
        int hole=0;uint64_t b;
        rc=block_pointer(raw,j,&b,&hole);if(rc)return rc;
        if(hole||b>=v->fbb.total||!(v->used[b/8]&(1u<<(b%8))))return IFS_FS_CORRUPT;
        f->at[j]=(unsigned)b;
    }
    make_descriptor(f,3,raw);return page_io(v,inode_at(f->slot),raw,DESCRIPTOR,1);
}
/* Reconcile allocation against the entire root and all descriptor slots.
 * The only permitted surplus is a single unlinked replacement or retired
 * descriptor. Reject unexplained allocated blocks. Reclamation is
 * performed exclusively by explicit recovery. */
static int inspect(Volume *v,State *s,int *pending)
{
    *pending=0;int rc=geometry(v,s);if(rc)return rc;
    if(v->block!=MB||v->fdc.items!=ITEMS||v->fdc.total!=ITEMS||
       v->fdc.entries!=1||v->fdc.head!=HEAD||v->fbb.total!=s->total||
       v->fbb.items!=s->total||v->fbb.head!=HEAD||v->size!=(uint64_t)s->total*MB)
        return IFS_FS_UNSUPPORTED;
    rc=offline(v);if(rc)return rc;
    uint8_t page[4096];
    rc=read_bytes(v->h,VOL,page,512);if(rc)return rc;
    copy(s->volume,page+130,16);
    if(v->version==3u)copy(s->label,page+18,sizeof(s->label));
    copy(s->lvm,v->identity,16);copy(s->uuid,v->identity+16,16);
    rc=read_bytes(v->h,VOL+LVM_OFFSET,page,512);if(rc)return rc;
    s->created=(unsigned)(le64(page+104)/1000000u);
    if(v->version==5u) {
        rc=read_bytes(v->h,data_at(2),page,512);if(rc)return rc;
        copy(s->label,page+29,sizeof(s->label));
    }
    volume_header(v,s,page);rc=page_io(v,VOL,page,512,1);if(rc)return rc;
    /* Read the native root size before verifying the system descriptors.
     * Preserve the shorter directory on existing 0.2 volumes. */
    uint64_t root_bytes=le64(v->root+MDH+20);
    if(root_bytes==LEGACY_SIZE){
        s->root_bytes=LEGACY_SIZE;
        s->slots=LEGACY_SIZE/DIR_RECORD-(SYS+1);
    }else if(root_bytes!=ROOT_SIZE)return IFS_FS_UNSUPPORTED;
    rc=system_records(v,s,1);if(rc)return rc;
    uint8_t *root=reserve(v,ROOT_SIZE);if(!root)return IFS_FS_NO_MEMORY;
    rc=read_bytes(v->h,data_at(ROOT),root,s->root_bytes);
    for(unsigned i=0;i<s->slots&&!rc;i++){
        File *f=s->file+i;
        rc=decode_regular(v,root+record_offset(SYS-1+i),f);
        if(f->len)for(unsigned j=0;j<i;j++)if(s->file[j].len==f->len&&
            name_match((const uint8_t *)s->file[j].name,f->name,f->len))rc=IFS_FS_CORRUPT;
    }
    if(!rc){make_directory(s,root);rc=page_io(v,data_at(ROOT),root,s->root_bytes,1);}
    release(v,root);if(rc)return rc;
    Ownership o;rc=owners(s,&o);if(rc)return rc;
    unsigned extra=0,orphan=0,accounted=0;
    for(unsigned b=0;b<s->total;b++){
        int used=!!(v->used[b/8]&(1u<<(b%8)));
        if(o.block[b]&&!used)return IFS_FS_CORRUPT;
        if(!o.block[b]&&used)extra++;
    }
    rc=read_bytes(v->h,data_at(FDC)+HEAD,page,STRIDE);if(rc)return rc;
    for(unsigned i=0;i<ITEMS;i++){
        int used=!(page[MDH+16+i/8]&(1u<<(i%8)));
        if(o.fd[i]&&!used)return IFS_FS_CORRUPT;
        if(!o.fd[i]&&used){
            if(++orphan>1)return IFS_FS_CORRUPT;
            uint8_t stale[DESCRIPTOR];
            rc=descriptor(v,fid(i),stale,0);if(rc)return rc;
            if(le32(stale+MDH+12)!=3||le32(stale+MDH+68)!=1||
               le64(stale+MDH+20)>PTR_COUNT*MB||le64(stale+MDH+36)>PTR_COUNT)
                return IFS_FS_CORRUPT;
            File retired={.slot=i,.generation=le32(stale+MDH+4),.size=le32(stale+MDH+20),
                          .stamp=le32(stale+MDH+44),.count=le32(stale+MDH+36)};
            if(!retired.generation||retired.count!=blocks(retired.size))return IFS_FS_CORRUPT;
            uint8_t seen[MAX_BLOCKS]={0};
            for(unsigned j=0;j<retired.count;j++){
                uint64_t b=0;int hole=0;rc=block_pointer(stale,j,&b,&hole);
                if(rc||hole||b<FIRST||b>=s->total||seen[b]||
                   !(v->used[b/8]&(1u<<(b%8))))return IFS_FS_CORRUPT;
                retired.at[j]=(unsigned)b;seen[b]=1;
                if(!o.block[b])accounted++;
            }
            make_descriptor(&retired,3,stale);
            rc=page_io(v,inode_at(i),stale,DESCRIPTOR,1);if(rc)return rc;
        }
    }
    if(extra!=accounted||extra>PTR_COUNT)return IFS_FS_CORRUPT;
    *pending=(extra||orphan);
    return *pending?0:write_ownership(v,s,&o,1);
}
static int format_impl(const IfsFsHostRuntimeV2 *h,uint32_t variant,const char *label,uint32_t flags)
{
    if(!ifs_fs_host_v2_valid(h))return IFS_FS_INVALID;
    if(h->capabilities&IFS_FS_HOST_READ_ONLY)return IFS_FS_ACCESS;
    if((variant!=3 && variant!=5)||flags)return IFS_FS_UNSUPPORTED;
    Volume v={.version=variant};ifs_fs_session_copy_host_v2(&v.runtime,h);v.h=&v.runtime;
    State *s=reserve(&v,sizeof(*s));if(!s)return IFS_FS_NO_MEMORY;
    int rc=geometry(&v,s);if(rc)goto done;
    v.size=(uint64_t)s->total*MB;v.block=MB;
    if(!label||!*label)label="datastore";
    for(unsigned i=0;label[i];i++){
        if(i>=27||label[i]<32||label[i]>126||label[i]=='/'){rc=IFS_FS_INVALID;goto done;}
        s->label[i]=(uint8_t)label[i];
    }
    uint8_t p[4096];rc=read_bytes(h,VOL,p,512);if(rc)goto done;
    if(le32(p)==0xc001d00du){
        uint32_t ver=0;rc=identify(h,&ver);
        if(!rc&&ver!=variant)rc=IFS_FS_UNSUPPORTED;
        if(!rc&&ver==5u) {
            Volume *existing=NULL;int pending=0;
            rc=open_volume(h,&existing);
            if(!rc)rc=inspect(existing,s,&pending);
            if(!rc&&pending)rc=IFS_FS_BUSY;
            if(existing)destroy(existing);
            if(!rc){
                rc=geometry(&v,s);
                if(!rc)for(unsigned i=0;label[i];i++)s->label[i]=(uint8_t)label[i];
            }
        }
        if(!rc)rc=offline(&v);
        if(rc)goto done;
    }
    rc=ifs_fs_host_random_bytes_v2(h,s->volume,16);
    if(!rc)rc=ifs_fs_host_random_bytes_v2(h,s->lvm,16);
    if(!rc)rc=ifs_fs_host_random_bytes_v2(h,s->uuid,16);
    if(rc)goto done;
    s->created=now(&v);
    uint8_t *chunk=reserve(&v,65536);if(!chunk){rc=IFS_FS_NO_MEMORY;goto done;}
    zero(chunk,65536);rc=page_io(&v,VOL,chunk,4096,0);
    if(!rc)rc=barrier(&v);
    for(uint64_t at=0;!rc&&at<(uint64_t)FIRST*MB;at+=65536)
        rc=page_io(&v,DATA+at,chunk,65536,0);
    for(unsigned at=0x300000u;!rc&&at<HB_END;at+=65536){
        zero(chunk,65536);
        for(unsigned j=0;j<65536;j+=512){
            p32(chunk+j,0xabcdef01u);p64(chunk+j+4,at+j);
        }
        rc=page_io(&v,DATA+at,chunk,65536,0);
    }
    release(&v,chunk);
    if(!rc)rc=system_records(&v,s,0);
    Ownership o;if(!rc)rc=owners(s,&o);
    if(!rc)rc=write_ownership(&v,s,&o,0);
    if(!rc){
        uint8_t *root=reserve(&v,ROOT_SIZE);if(!root){rc=IFS_FS_NO_MEMORY;goto done;}
        make_directory(s,root);rc=page_io(&v,data_at(ROOT),root,ROOT_SIZE,0);release(&v,root);
    }
    if(!rc)rc=barrier(&v);
    volume_header(&v,s,p);
    if(!rc)rc=page_io(&v,VOL,p,512,0);
    if(!rc)rc=barrier(&v);
    if(!rc){
        Volume *fresh=NULL;int pending=0;
        rc=open_volume(h,&fresh);
        if(!rc)rc=inspect(fresh,s,&pending);
        if(!rc&&pending)rc=IFS_FS_CORRUPT;
        if(fresh)destroy(fresh);
    }
done:
    release(&v,s);return rc;
}
static int profile(IfsFsFormatProfileV2 *p)
{
    if(!p||p->structure_bytes<sizeof(*p))return IFS_FS_INVALID;
    *p=(IfsFsFormatProfileV2){.structure_bytes=sizeof(*p),
        .flags=IFS_FS_FORMAT_ACCEPTS_LABEL|IFS_FS_FORMAT_REQUIRE_CHECK,
        .format_variant=3,.probe_variant=3,.exact_block_bytes=MB,
        .layout=IFS_FS_LAYOUT_MULTI_EXTENT,.minimum_bytes=288u<<20,
        .recommended_bytes=512u<<20,.maximum_bytes=UINT64_C(2)<<30};
    return 0;
}
static int get_choice(uint32_t index,IfsFsFormatChoiceV2 *out)
{
    if(!out||out->structure_bytes<sizeof(*out))return IFS_FS_INVALID;
    if(index>=2u)return IFS_FS_END;
    *out=(IfsFsFormatChoiceV2){.structure_bytes=sizeof(*out),
            .profile={.structure_bytes=sizeof(out->profile)}};
    int rc=profile(&out->profile);if(rc)return rc;
    out->profile.format_variant=out->profile.probe_variant=index?5u:3u;
    out->alternate_probe_variant=out->profile.probe_variant;
    copy(out->name,index?"VMFS5":"VMFS3",6u);
    return IFS_FS_OK;
}
static const IfsFsFormatChoicesOpsV2 format_ops={
    .base={.header={2,sizeof(format_ops),IFS_FS_GROUP_FORMAT_PROFILE,0,IFS_FS_FORMAT_PROFILE_DEFAULT},
           .get_default=profile},
    .get_choice=get_choice};
