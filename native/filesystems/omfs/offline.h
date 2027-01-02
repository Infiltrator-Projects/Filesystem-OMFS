/* SPDX-License-Identifier: GPL-3.0-or-later
 * Native two-copy OMFS profile. All addresses are partition-relative. */
enum { OB=4096, OD=3, OMAP=5, OMAX=4096 };
/* System records occupy the leading bytes of each mirrored data block.
 * Use the on-disk size, including after moving between host devices. */
static unsigned buckets(const Volume *v){return (v->sys-DIR_START)/8;}
#define OMIN (UINT64_C(8)<<20)
#define OLIMIT (UINT64_C(64)<<30)
static void put32(uint8_t *p,uint32_t x)
{for(unsigned i=0;i<4;i++)p[3-i]=(uint8_t)(x>>(8*i));}
static void put64(uint8_t *p,uint64_t x)
{put32(p,(uint32_t)(x>>32));put32(p+4,(uint32_t)x);}
static void seal(const Volume *v,uint8_t *p,uint64_t id,uint8_t type)
{
    put64(p,id);put32(p+8,v->sys-HEADER);
    uint16_t crc=crc16(p+HEADER,v->sys-HEADER);
    p[12]=(uint8_t)(crc>>8);p[13]=(uint8_t)crc;
    p[16]=1;p[17]=type;p[18]=0xd2;p[19]=0;
    for(unsigned i=0;i<19;i++)p[19]^=p[i];
}
static void setbit(uint8_t *map,uint64_t i,int value)
{
    uint8_t mask=(uint8_t)(1u<<(i%8));
    if(value)map[i/8]|=mask;else map[i/8]&=(uint8_t)~mask;
}
static unsigned isset(const uint8_t *map,uint64_t i)
{return (map[i/8]>>(i%8))&1u;}
static int exclusive(const IfsFsHostRuntimeV2 *h)
{
    return !(h->capabilities&IFS_FS_HOST_READ_ONLY)&&
        (h->capabilities&IFS_FS_HOST_EXCLUSIVE)&&(h->capabilities&IFS_FS_HOST_DURABLE)&&
        h->write_at&&h->flush;
}
static int durable(const Volume *v)
{return v->host.flush(v->host.context)?IFS_FS_IO_ERROR:IFS_FS_OK;}
static int store_bytes(const Volume *v,uint64_t at,const uint8_t *data,uint32_t n)
{
    int rc=ifs_fs_host_write_bytes_v2(&v->host,at,data,n);
    uint8_t back[OB];
    for(uint32_t pos=0;!rc&&pos<n;){
        uint32_t len=n-pos<OB?n-pos:OB;
        rc=read_bytes(v,at+pos,back,len);
        if(!rc&&!same((const char *)data+pos,(const char *)back,len))rc=IFS_FS_IO_ERROR;
        pos+=len;
    }
    return rc;
}
static int profile(IfsFsFormatProfileV2 *p)
{
    if(!p||p->structure_bytes<sizeof(*p))return IFS_FS_INVALID;
    *p=(IfsFsFormatProfileV2){.structure_bytes=sizeof(*p),.format_variant=1,.probe_variant=1,
        .flags=IFS_FS_FORMAT_ACCEPTS_LABEL|IFS_FS_FORMAT_REQUIRE_CHECK,.exact_block_bytes=OB,
        .minimum_bytes=OMIN,.recommended_bytes=UINT64_C(2048)<<20,.maximum_bytes=OLIMIT,
        .layout=IFS_FS_LAYOUT_MULTI_EXTENT};
    return IFS_FS_OK;
}
static const IfsFsFormatProfileOpsV2 format_ops={
    .header={2,sizeof(format_ops),IFS_FS_GROUP_FORMAT_PROFILE,0,IFS_FS_FORMAT_PROFILE_DEFAULT},
    .get_default=profile};
static int format_impl(const IfsFsHostRuntimeV2 *h,uint32_t variant,const char *name,uint32_t flags)
{
    if(!ifs_fs_host_v2_valid(h))return IFS_FS_INVALID;
    if(!exclusive(h))return IFS_FS_ACCESS;
    if(variant!=1||flags||h->volume_bytes%OB||h->volume_bytes<OMIN||
       h->volume_bytes>OLIMIT||h->logical_sector_bytes>OB)return IFS_FS_UNSUPPORTED;
    for(unsigned i=0;i<SLOTS;i++)if(slots[i].token)return IFS_FS_BUSY;
    if(!name)name="";
    unsigned n=bounded_name((const uint8_t *)name);
    if(n>=MAX_NAME)return IFS_FS_INVALID;
    Volume v={0};
    copy(&v.host,h,h->structure_bytes<sizeof(v.host)?h->structure_bytes:sizeof(v.host));
    v.blocks=h->volume_bytes/OB;
    v.sys=h->logical_sector_bytes>2048u?OB:2048u;
    const uint64_t maps=(v.blocks+OB*8-1)/(OB*8),first=OMAP+maps;
    if(cancel(&v))return IFS_FS_BUSY;
    uint8_t raw[OB]={0};
    int rc=store_bytes(&v,0,raw,OB);
    if(rc||(rc=durable(&v)))return rc;
    put64(raw+32,v.blocks);put64(raw+40,OD);put64(raw+48,OMAP);
    put32(raw+56,OB);put32(raw+60,1);put64(raw+64,2);copy(raw+72,name,n);
    seal(&v,raw,1,'s');
    for(unsigned i=1;i<3;i++)if((rc=store_bytes(&v,i*OB,raw,OB)))return rc;
    zero(raw,OB);put64(raw+24,NONE);put64(raw+32,NONE);
    raw[83]='D';put32(raw+84,1);put64(raw+408,v.sys);
    for(unsigned i=DIR_START;i<v.sys;i++)raw[i]=255;
    seal(&v,raw,OD,'e');
    for(unsigned i=OD;i<OMAP;i++)if((rc=store_bytes(&v,i*OB,raw,OB)))return rc;
    for(uint64_t i=0;i<maps;i++){
        zero(raw,OB);
        for(uint64_t b=0;b<OB*8;b++){
            uint64_t pos=i*OB*8+b;
            if(pos<first||pos>=v.blocks)setbit(raw,b,1);
        }
        if(cancel(&v))return IFS_FS_BUSY;
        if((rc=store_bytes(&v,(OMAP+i)*OB,raw,OB)))return rc;
    }
    if((rc=durable(&v)))return rc;
    zero(raw,OB);copy(raw,name,n);put64(raw+256,1);put64(raw+264,v.blocks);
    put32(raw+272,0xc2993d87u);put32(raw+276,OB);put32(raw+280,2);put32(raw+284,v.sys);
    if((rc=store_bytes(&v,0,raw,OB))||(rc=durable(&v)))return rc;
    Volume fresh={0};rc=open_volume(h,&fresh);
    if(!rc)rc=load_bitmap(&fresh);
    if(!rc&&fresh.free_blocks!=v.blocks-first)rc=IFS_FS_CORRUPT;
    dispose(&fresh);
    return rc;
}
WRAP(format,(const IfsFsHostRuntimeV2 *h,uint32_t mode,const char *name,uint32_t flags),format_impl(h,mode,name,flags))
static int extent_page(void *handle,const char *path,uint64_t first,IfsFsExtentV2 *out,uint32_t cap,uint32_t *written)
{
    if(!written)return IFS_FS_INVALID;
    *written=0;
    if(!out||!cap||!path)return IFS_FS_INVALID;
    if(!enter())return IFS_FS_BUSY;
    Volume *v=mounted(handle);Node node;
    if(!v)return leave(IFS_FS_INVALID);
    int rc=resolve(v,path,&node);
    if(rc)return leave(rc);
    if(node.type!=IFS_FS_ENTRY_FILE)return leave(IFS_FS_UNSUPPORTED);
    Map *m=v->host.allocate(v->host.context,sizeof(*m));
    if(!m)return leave(IFS_FS_NO_MEMORY);
    rc=build_map(v,&node,m);
    if(!rc){
        uint64_t logical=0;
        for(uint32_t i=0;i<m->runs&&logical<node.size&&*written<cap;i++){
            uint64_t n=m->data[i].count*v->block;
            if(n>node.size-logical)n=node.size-logical;
            if(i>=first)out[(*written)++]=(IfsFsExtentV2){.logical_offset=logical,
                .physical_offset=m->data[i].block*v->block,.length=n};
            logical+=n;
        }
        if(!*written)rc=IFS_FS_END;
    }
    v->host.release(v->host.context,m);return leave(rc);
}
/* Bounded offline updates. The native directory and inode copies identify
 * candidate trees. Only a complete census can decide which copy agrees
 * with the live allocation bitmap. Never infer ownership from free gaps. */
static uint32_t mapsize(const Volume *v){return (uint32_t)((v->blocks+7)/8);}
static uint64_t firstdata(const Volume *v){return OMAP+v->bitmap_blocks;}
static void drop(const Volume *v,void *p){if(p)v->host.release(v->host.context,p);}
static unsigned bucket(const Volume *v,const char *s,unsigned n)
{
    uint32_t result=0;
    for(unsigned j=0;j<n;j++){
        uint32_t b=(unsigned char)s[j];
        if(b>='A'&&b<='Z')b+='a'-'A';
        result^=b<<(j%24);
    }
    return result%buckets(v);
}
static int normal_name(const char *s,unsigned n)
{
    if(!n||n>=MAX_NAME||(n==1&&s[0]=='.')||(n==2&&same(s,"..",2)))return 0;
    for(unsigned i=0;i<n;i++)if(s[i]<32||(unsigned char)s[i]>126||s[i]=='/'||s[i]=='\\')return 0;
    return 1;
}
static int claim(const Volume *v,uint8_t *map,uint64_t at,uint64_t count)
{
    if(at<firstdata(v)||!span(v,at,count))return IFS_FS_CORRUPT;
    for(uint64_t i=at;i<at+count;i++){
        if(isset(map,i))return IFS_FS_CORRUPT;
        setbit(map,i,1);
    }
    return IFS_FS_OK;
}
static int candidate(const Volume *v,uint64_t b,uint8_t *raw,Node *node,uint64_t *different)
{
    int rc=inode(v,b,node,raw);
    if(rc)return rc;
    uint8_t other[MAX_SYS];
    rc=read_bytes(v,(b+1-v->mirror)*OB,other,v->sys);
    if(rc)return rc;
    if(!same((const char *)raw,(const char *)other,v->sys)){
        if(*different&&*different!=b)return IFS_FS_CORRUPT;
        if(!same((const char *)raw,(const char *)other,12)||
           !same((const char *)raw+14,(const char *)other+14,5)||
           !same((const char *)raw+20,(const char *)other+20,388))return IFS_FS_CORRUPT;
        *different=b;
    }
    return IFS_FS_OK;
}
static int census(const Volume *v,uint8_t *owned,Map *m,uint64_t *different,unsigned *files)
{
    uint8_t dir[MAX_SYS],raw[MAX_SYS];Node root;
    int rc=candidate(v,OD,dir,&root,different);
    if(rc)return rc;
    if(root.parent!=NONE||root.sibling!=NONE||root.type!=IFS_FS_ENTRY_DIRECTORY)return IFS_FS_UNSUPPORTED;
    zero(owned,mapsize(v));
    for(uint64_t i=0;i<firstdata(v);i++)setbit(owned,i,1);
    for(uint64_t i=v->blocks;i<(uint64_t)mapsize(v)*8;i++)setbit(owned,i,1);
    *files=0;
    for(unsigned k=0;k<buckets(v);k++){
        uint64_t id=be64(dir+DIR_START+8*k);
        while(id!=NONE){
            if(++*files>OMAX)return IFS_FS_UNSUPPORTED;
            Node f;
            if((rc=claim(v,owned,id,2))||(rc=candidate(v,id,raw,&f,different)))return rc;
            if(f.type!=IFS_FS_ENTRY_FILE||f.parent!=OD||!normal_name(f.name,f.n)||
               bucket(v,f.name,f.n)!=k||be64(raw+EXT_START)!=NONE)return IFS_FS_UNSUPPORTED;
            if((rc=build_map(v,&f,m)))return rc;
            uint64_t amount=0;
            for(unsigned j=0;j<m->runs;j++){
                Run run=m->data[j];
                if((rc=claim(v,owned,run.block,run.count)))return rc;
                amount+=run.count;
            }
            if(amount!=(f.size+OB-1)/OB)return IFS_FS_UNSUPPORTED;
            id=f.sibling;
        }
    }
    return IFS_FS_OK;
}
static int inspect_copies(Volume *v,uint64_t *different,unsigned *choice,unsigned *count)
{
    *different=0;*choice=0;
    if(v->block!=OB||(v->sys!=2048u&&v->sys!=OB)||v->root!=OD||v->bitmap!=OMAP||v->system!=1||
       v->mirrors!=2||v->host.volume_bytes!=v->blocks*OB||
       v->host.volume_bytes<OMIN||v->host.volume_bytes>OLIMIT||
       v->host.logical_sector_bytes>OB)return IFS_FS_UNSUPPORTED;
    uint8_t head[MAX_SYS],dupe[MAX_SYS];
    int rc=record(v,1,'s',head);
    if(rc||(rc=read_bytes(v,2*OB,dupe,v->sys)))return rc;
    if(be32(head+60)!=1||be32(head+8)!=v->sys-HEADER||
       !same((const char *)head,(const char *)dupe,v->sys))return IFS_FS_UNSUPPORTED;
    for(uint32_t at=0;at<mapsize(v);){
        unsigned n=mapsize(v)-at;if(n>v->sys)n=v->sys;
        if((rc=read_bytes(v,OMAP*OB+at,head,n)))return rc;
        if(!same((const char *)head,(const char *)v->bits+at,n))return IFS_FS_CORRUPT;
        at+=n;
    }
    Map *map=v->host.allocate(v->host.context,sizeof(*map));
    uint8_t *owners=v->host.allocate(v->host.context,mapsize(v));
    unsigned matches=0;
    if(!map||!owners)rc=IFS_FS_NO_MEMORY;
    /* Parse both possible trees without trusting live allocation bits.
     * The candidate ownership maps must independently account for every bit. */
    Volume scan=*v;scan.bits=NULL;
    for(unsigned i=0;i<2&&!rc;i++){
        scan.mirror=i;
        unsigned files=0;
        rc=census(&scan,owners,map,different,&files);
        if(!rc&&same((const char *)owners,(const char *)v->bits,mapsize(v))){
            matches++;*choice=i;*count=files;
        }
        if(!*different)break;
    }
    drop(v,map);drop(v,owners);
    if(rc)return rc;
    return matches==1?IFS_FS_OK:IFS_FS_CORRUPT;
}
static int writable_profile(Volume *v)
{
    unsigned files=0;
    return inspect_copies(v,&v->pending,&v->choice,&files);
}
static int clean(Volume *v,unsigned *count)
{
    uint64_t id;unsigned choice;
    int rc=inspect_copies(v,&id,&choice,count);
    return rc?rc:id?IFS_FS_CORRUPT:IFS_FS_OK;
}
static int check_impl(void *handle,uint32_t flags,uint64_t *errors)
{
    Volume *v=mounted(handle);
    if(!v||flags||!errors)return IFS_FS_INVALID;
    unsigned count;int rc=clean(v,&count);
    *errors=rc==IFS_FS_CORRUPT?1:0;
    return rc;
}
WRAP(volume_check,(void *h,uint32_t f,uint64_t *n),check_impl(h,f,n))
static int writer(Volume *v)
{
    if(!v)return IFS_FS_INVALID;
    if(!exclusive(&v->host))return IFS_FS_ACCESS;
    if(v->plan||cancel(v))return IFS_FS_BUSY;
    return IFS_FS_OK;
}
static int sync_impl(void *p)
{
    Volume *v=mounted(p);
    if(!v)return IFS_FS_INVALID;
    return exclusive(&v->host)?durable(v):IFS_FS_ACCESS;
}
WRAP(volume_sync,(void *h),sync_impl(h))
static int recover_impl(void *handle,uint32_t flags,uint64_t *repaired)
{
    if(!repaired||flags)return IFS_FS_INVALID;
    *repaired=0;
    Volume *v=lookup(handle);int rc=writer(v);
    if(rc)return rc;
    if(v->fault)return IFS_FS_IO_ERROR;
    uint64_t id;unsigned choice,files;
    if((rc=inspect_copies(v,&id,&choice,&files)))return rc;
    if(id!=v->pending||choice!=v->choice)return IFS_FS_BUSY;
    if(!id)return IFS_FS_OK;
    uint8_t raw[MAX_SYS];
    if((rc=read_bytes(v,(id+choice)*OB,raw,v->sys)))return rc;
    v->fault=1;
    if((rc=store_bytes(v,(id+1-choice)*OB,raw,v->sys))||(rc=durable(v))||
       (rc=clean(v,&files)))return rc;
    v->pending=0;v->fault=0;v->choice=0;*repaired=1;
    return IFS_FS_OK;
}
WRAP(recover,(void *h,uint32_t flags,uint64_t *n),recover_impl(h,flags,n))
/* Publish a disjoint allocation. At each completed barrier the bitmap is
 * the ownership proof for exactly one of the old and new native copies.
 * Torn bitmap I/O or two inconsistent records must fail closed. */
static int publish(Volume *v,uint64_t id,uint8_t *next,uint8_t *bits)
{
    seal(v,next,id,'e');
    int rc=durable(v);
    if(rc)return rc;
    v->fault=1;
    if((rc=store_bytes(v,(id+1)*OB,next,v->sys))||(rc=durable(v)))return rc;
    if((rc=store_bytes(v,OMAP*OB,bits,mapsize(v)))||(rc=durable(v)))return rc;
    if((rc=store_bytes(v,id*OB,next,v->sys))||(rc=durable(v)))return rc;
    uint64_t available=0;
    for(uint64_t b=0;b<v->blocks;b++)available+=!isset(bits,b);
    v->free_blocks=available;
    copy(v->bits,bits,mapsize(v));v->fault=0;
    return IFS_FS_OK;
}
static uint64_t space(const Volume *v,const uint8_t *bits,uint64_t count)
{
    uint64_t n=0;
    for(uint64_t b=firstdata(v);b<v->blocks;b++){
        if(isset(bits,b))n=0;
        else if(++n==count)return b+1-count;
    }
    return NONE;
}
static uint8_t *copy_map(Volume *v)
{
    uint8_t *b=v->host.allocate(v->host.context,mapsize(v));
    if(b)copy(b,v->bits,mapsize(v));
    return b;
}
static int create_impl(void *h,const char *path,uint32_t type)
{
    Volume *v=mounted(h);int rc=writer(v);
    if(rc)return rc;
    if(type!=IFS_FS_ENTRY_FILE)return IFS_FS_UNSUPPORTED;
    if(!path||path[0]!='/')return IFS_FS_INVALID;
    unsigned n=bounded_name((const uint8_t *)path+1);
    if(!normal_name(path+1,n))return IFS_FS_INVALID;
    Node node;rc=resolve(v,path,&node);
    if(!rc)return IFS_FS_EXISTS;
    if(rc!=IFS_FS_NOT_FOUND)return rc;
    unsigned count;
    if((rc=clean(v,&count)))return rc;
    if(count==OMAX)return IFS_FS_NO_SPACE;
    uint64_t id=space(v,v->bits,2);if(id==NONE)return IFS_FS_NO_SPACE;
    uint8_t root[MAX_SYS],file[MAX_SYS]={0};
    if((rc=record(v,OD,'e',root)))return rc;
    unsigned slot=DIR_START+8*bucket(v,path+1,n);
    put64(file+24,OD);put64(file+32,be64(root+slot));
    if(v->host.realtime_ns)put64(file+40,v->host.realtime_ns(v->host.context)/1000000);
    file[83]='F';put32(file+84,1);copy(file+152,path+1,n);
    put64(file+EXT_START,NONE);put32(file+EXT_START+8,1);put32(file+EXT_START+12,0x22);
    put64(file+EXT_START+16,NONE);put64(file+EXT_START+24,NONE);
    seal(v,file,id,'e');
    uint8_t *bits=copy_map(v);if(!bits)return IFS_FS_NO_MEMORY;
    setbit(bits,id,1);setbit(bits,id+1,1);put64(root+slot,id);
    rc=store_bytes(v,id*OB,file,v->sys);
    if(!rc)rc=store_bytes(v,(id+1)*OB,file,v->sys);
    if(!rc)rc=publish(v,OD,root,bits);
    drop(v,bits);return rc;
}
WRAP(create_file,(void *h,const char *path,uint32_t type),create_impl(h,path,type))
static int append_run(const Volume *v,uint8_t *raw,uint64_t physical,uint64_t n,unsigned *count)
{
    uint8_t *at=raw+EXT_START+16+16*(*count);
    if(*count&&be64(at-16)+be64(at-8)==physical){
        put64(at-8,be64(at-8)+n);return IFS_FS_OK;
    }
    if(*count>=(v->sys-EXT_START-16)/16-1)return IFS_FS_NO_SPACE;
    put64(at,physical);put64(at+8,n);++*count;
    return IFS_FS_OK;
}
static void finish_table(uint8_t *raw,unsigned count,uint64_t size)
{
    put64(raw+408,size);
    uint8_t *t=raw+EXT_START;
    put64(t,NONE);put32(t+8,count+1);put32(t+12,0x22);
    t+=16*(count+1);put64(t,NONE);put64(t+8,~((size+OB-1)/OB));
}
static int change_blocks(Volume *v,const Node *f,uint64_t at,const uint8_t *src,
                         uint32_t n,uint64_t target,Map *old,uint8_t *bits)
{
    uint8_t raw[MAX_SYS],data[OB];
    int rc=record(v,f->block,'e',raw);
    if(rc||(rc=build_map(v,f,old)))return rc;
    if(old->ntables!=1)return IFS_FS_UNSUPPORTED;
    const int move=target!=NONE;
    const uint64_t end=at+n,size=!move&&!n?at:(end>f->size?end:f->size);
    const uint64_t blocks=(size+OB-1)/OB,original=(f->size+OB-1)/OB;
    if(blocks>v->blocks)return IFS_FS_NO_SPACE;
    if(move&&(!span(v,target,blocks)||target<firstdata(v)))return IFS_FS_INVALID;
    uint64_t offset=0,freepos=firstdata(v);
    unsigned run=0,count=0;
    zero(raw+EXT_START,v->sys-EXT_START);
    for(uint64_t i=0;i<blocks;i++){
        if(cancel(v))return IFS_FS_BUSY;
        uint64_t pos=i*OB,physical=NONE;
        if(i<original){
            if(run>=old->runs)return IFS_FS_CORRUPT;
            physical=old->data[run].block+offset;
            if(++offset==old->data[run].count){run++;offset=0;}
        }
        if(move||physical==NONE||(pos<end&&pos+OB>at)||
           (size>f->size&&pos+OB>f->size)){
            if(move)freepos=target+i;
            else while(freepos<v->blocks&&isset(v->bits,freepos))freepos++;
            if(freepos>=v->blocks)return IFS_FS_NO_SPACE;
            if(isset(v->bits,freepos))return IFS_FS_BUSY;
            if(physical!=NONE){
                if((rc=read_bytes(v,physical*OB,data,OB)))return rc;
                if(pos+OB>f->size)zero(data+(f->size-pos),OB-(size_t)(f->size-pos));
                setbit(bits,physical,0);
            }else zero(data,OB);
            if(n&&!move&&pos<end&&pos+OB>at){
                uint64_t lo=pos>at?pos:at,hi=pos+OB<end?pos+OB:end;
                copy(data+(lo-pos),src+(lo-at),(size_t)(hi-lo));
            }
            physical=freepos++;setbit(bits,physical,1);
            rc=store_bytes(v,physical*OB,data,OB);
            if(rc)return rc;
        }
        if((rc=append_run(v,raw,physical,1,&count)))return rc;
    }
    for(;run<old->runs;run++,offset=0)
        for(uint64_t j=offset;j<old->data[run].count;j++)setbit(bits,old->data[run].block+j,0);
    finish_table(raw,count,size);
    return publish(v,f->block,raw,bits);
}
static int replace(Volume *v,const Node *f,uint64_t at,const void *src,uint32_t n,uint64_t dest)
{
    Map *old=v->host.allocate(v->host.context,sizeof(*old));
    uint8_t *bits=copy_map(v);
    int rc=old&&bits?change_blocks(v,f,at,src,n,dest,old,bits):IFS_FS_NO_MEMORY;
    drop(v,old);drop(v,bits);
    return rc;
}
static int write_impl(void *handle,const char *path,uint64_t at,const void *src,uint32_t n)
{
    Volume *v=mounted(handle);int rc=writer(v);
    if(rc)return rc;
    if((!src&&n)||at>v->host.volume_bytes||n>v->host.volume_bytes-at)return IFS_FS_INVALID;
    Node f;
    if((rc=resolve(v,path,&f)))return rc;
    if(f.type!=IFS_FS_ENTRY_FILE)return IFS_FS_INVALID;
    if(!n)return IFS_FS_OK;
    unsigned files;
    if((rc=clean(v,&files)))return rc;
    return replace(v,&f,at,src,n,NONE);
}
WRAP(write_file,(void *h,const char *path,uint64_t at,const void *data,uint32_t n),write_impl(h,path,at,data,n))

/* Copy the bucket prefix before switching a single mirrored root record.
 * A reader can therefore follow either complete chain until bitmap publication. */
static int stage_node(Volume *v,uint8_t *bits,uint8_t *raw,uint64_t old,
                      uint64_t *head,uint64_t *cursor)
{
    while(*cursor+1<v->blocks&&(isset(v->bits,*cursor)||isset(v->bits,*cursor+1)))++*cursor;
    if(*cursor+1>=v->blocks)return IFS_FS_NO_SPACE;
    uint64_t id=*cursor;*cursor+=2;
    put64(raw+32,*head);seal(v,raw,id,'e');
    int rc=store_bytes(v,id*OB,raw,v->sys);
    if(!rc)rc=store_bytes(v,(id+1)*OB,raw,v->sys);
    if(rc)return rc;
    setbit(bits,old,0);setbit(bits,old+1,0);
    setbit(bits,id,1);setbit(bits,id+1,1);*head=id;
    return IFS_FS_OK;
}
static int edit_bucket(Volume *v,const Node *f,const char *to,unsigned n,uint8_t *bits,
                       uint64_t *prefix,unsigned files)
{
    uint8_t root[MAX_SYS],raw[MAX_SYS];
    int rc=record(v,OD,'e',root);if(rc)return rc;
    unsigned slot=DIR_START+8*bucket(v,f->name,f->n),count=0;
    uint64_t head=be64(root+slot),cursor=firstdata(v);
    while(head!=f->block){
        if(head==NONE||count>=files)return IFS_FS_CORRUPT;
        prefix[count++]=head;
        if((rc=record(v,head,'e',raw)))return rc;
        head=be64(raw+32);
    }
    head=f->sibling;
    while(count){
        uint64_t id=prefix[--count];
        if((rc=record(v,id,'e',raw))||(rc=stage_node(v,bits,raw,id,&head,&cursor)))return rc;
    }
    put64(root+slot,head);
    if(to){
        slot=DIR_START+8*bucket(v,to+1,n);head=be64(root+slot);
        if((rc=record(v,f->block,'e',raw)))return rc;
        zero(raw+152,MAX_NAME);copy(raw+152,to+1,n);
        if((rc=stage_node(v,bits,raw,f->block,&head,&cursor)))return rc;
        put64(root+slot,head);
    }else{
        Map *map=v->host.allocate(v->host.context,sizeof(*map));
        if(!map)return IFS_FS_NO_MEMORY;
        rc=build_map(v,f,map);
        if(!rc)for(unsigned j=0;j<map->runs;j++)
            for(uint64_t i=0;i<map->data[j].count;i++)setbit(bits,map->data[j].block+i,0);
        drop(v,map);if(rc)return rc;
        setbit(bits,f->block,0);setbit(bits,f->block+1,0);
    }
    return publish(v,OD,root,bits);
}
static int edit_file(void *handle,const char *path,const char *to,uint64_t size,unsigned op)
{
    Volume *v=mounted(handle);int rc=writer(v);if(rc)return rc;
    if(!path||*path!='/')return IFS_FS_INVALID;
    Node f;rc=resolve(v,path,&f);if(rc)return rc;
    if(f.type!=IFS_FS_ENTRY_FILE||f.parent!=OD)return IFS_FS_INVALID;
    unsigned files,n=0;if((rc=clean(v,&files)))return rc;
    if(op==IFS_FS_CORE_TRUNCATE){
        if(size>v->host.volume_bytes)return IFS_FS_NO_SPACE;
        return size==f.size?IFS_FS_OK:replace(v,&f,size,NULL,0,NONE);
    }
    if(op==IFS_FS_CORE_RENAME){
        if(!to||*to!='/')return IFS_FS_INVALID;
        n=bounded_name((const uint8_t*)to+1);
        if(!normal_name(to+1,n))return IFS_FS_INVALID;
        Node other;rc=resolve(v,to,&other);
        if(!rc)return other.block==f.block?IFS_FS_OK:IFS_FS_EXISTS;
        if(rc!=IFS_FS_NOT_FOUND)return rc;
    }
    uint8_t *bits=copy_map(v);
    uint64_t *prefix=v->host.allocate(v->host.context,files*sizeof(*prefix));
    rc=bits&&prefix?edit_bucket(v,&f,to,n,bits,prefix,files):IFS_FS_NO_MEMORY;
    drop(v,prefix);drop(v,bits);return rc;
}
WRAP(remove_file,(void*h,const char*p),edit_file(h,p,NULL,0,IFS_FS_CORE_REMOVE))
WRAP(rename_file,(void*h,const char*p,const char*q),edit_file(h,p,q,0,IFS_FS_CORE_RENAME))
WRAP(truncate_file,(void*h,const char*p,uint64_t n),edit_file(h,p,NULL,n,IFS_FS_CORE_TRUNCATE))

typedef struct {uint64_t id,size,dest,gap;unsigned move;} Move;
typedef struct MovePlan {uintptr_t token;unsigned count,done;Move item[];} MovePlan;
static int gap_free(const Volume *v,const uint8_t *map,uint64_t at,uint64_t n)
{
    if(at>v->blocks||n>v->blocks-at)return 0;
    for(uint64_t b=at;b<at+n;b++)if(isset(map,b))return 0;
    return 1;
}
static int schedule(Volume *v,MovePlan *plan,uint8_t *busy,Map *m,unsigned policy,const char *path)
{
    uint8_t raw[MAX_SYS];
    for(unsigned i=0;i<plan->count;i++){
        Node f;int rc;
        if(path[1])rc=resolve(v,path,&f);
        else {
            Node dir;
            rc=inode(v,OD,&dir,raw);
            if(!rc)rc=child(v,&dir,NULL,0,i,&f);
        }
        if(rc)return rc;
        if(f.type!=IFS_FS_ENTRY_FILE)return IFS_FS_INVALID;
        unsigned j=i;
        while(j&&plan->item[j-1].size<f.size){plan->item[j]=plan->item[j-1];j--;}
        plan->item[j]=(Move){.id=f.block,.size=f.size};
    }
    for(unsigned i=0;i<plan->count;i++){
        Move *e=&plan->item[i];
        if(!e->size)continue;
        Node f;int rc=inode(v,e->id,&f,raw);
        if(rc||(rc=build_map(v,&f,m)))return rc;
        uint64_t blocks=(e->size+OB-1)/OB;
        e->gap=policy?(blocks+9)/10:0;
        if(m->runs==1&&gap_free(v,busy,m->data[0].block+blocks,e->gap))
            e->dest=m->data[0].block;
        else {
            e->dest=space(v,busy,blocks+e->gap);
            if(e->dest==NONE)return IFS_FS_NO_SPACE;
            e->move=1;
            for(unsigned j=0;j<m->runs;j++)
                for(uint64_t b=0;b<m->data[j].count;b++)setbit(busy,m->data[j].block+b,0);
        }
        for(uint64_t b=0;b<blocks+e->gap;b++)setbit(busy,e->dest+b,1);
    }
    return IFS_FS_OK;
}
static int plan_impl(void *h,const char *path,uint32_t policy,void **out)
{
    if(!out)return IFS_FS_INVALID;
    *out=NULL;
    if(!path||*path!='/'||(policy&&policy!=10))return IFS_FS_INVALID;
    /* Analysis computes a plan without writing. Execution requires
     * a new plan on an exclusive writer mount. */
    Volume *v=mounted(h);if(!v)return IFS_FS_INVALID;
    if(v->plan||cancel(v))return IFS_FS_BUSY;
    int rc=0;
    unsigned count;
    if((rc=clean(v,&count)))return rc;
    if(path[1])count=1;
    if(generation==UINTPTR_MAX)return IFS_FS_BUSY;
    MovePlan *plan=v->host.allocate(v->host.context,sizeof(*plan)+sizeof(Move)*count);
    uint8_t *busy=copy_map(v);
    Map *m=v->host.allocate(v->host.context,sizeof(*m));
    if(!plan||!busy||!m)rc=IFS_FS_NO_MEMORY;
    else{
        plan->count=count;plan->done=0;
        rc=schedule(v,plan,busy,m,policy,path);
    }
    drop(v,busy);drop(v,m);
    if(rc)drop(v,plan);
    else{plan->token=++generation;v->plan=plan;*out=(void *)plan->token;}
    return rc;
}
WRAP(plan_moves,(void *h,const char *s,uint32_t policy,void **p),plan_impl(h,s,policy,p))
static int verify_impl(void *handle,void *token)
{
    Volume *v=mounted(handle);
    if(!v||!v->plan||v->plan->token!=(uintptr_t)token)return IFS_FS_INVALID;
    MovePlan *plan=v->plan;
    if(plan->done!=1)return IFS_FS_BUSY;
    unsigned count;
    int rc=clean(v,&count);
    if(rc)return rc;
    Map *m=v->host.allocate(v->host.context,sizeof(*m));
    if(!m)return IFS_FS_NO_MEMORY;
    for(unsigned i=0;i<plan->count&&!rc;i++){
        Move *e=&plan->item[i];uint8_t raw[MAX_SYS];Node f;
        if((rc=inode(v,e->id,&f,raw))||(rc=build_map(v,&f,m)))break;
        uint64_t blocks=(e->size+OB-1)/OB;
        if(f.size!=e->size||m->runs!=(unsigned)(blocks!=0)||
           (blocks&&(m->data[0].block!=e->dest||
                      !gap_free(v,v->bits,e->dest+blocks,e->gap))))rc=IFS_FS_CORRUPT;
    }
    drop(v,m);return rc;
}
WRAP(verify_moves,(void *h,void *token),verify_impl(h,token))
static int execute_impl(void *handle,void *token,uint64_t *moved)
{
    if(!moved)return IFS_FS_INVALID;
    *moved=0;
    Volume *v=mounted(handle);
    if(!v||!v->plan||v->plan->token!=(uintptr_t)token)return IFS_FS_INVALID;
    if(!exclusive(&v->host))return IFS_FS_ACCESS;
    MovePlan *plan=v->plan;
    if(plan->done)return IFS_FS_BUSY;
    unsigned count;int rc=clean(v,&count);if(rc)return rc;
    plan->done=2;
    for(unsigned i=0;i<plan->count;i++){
        const Move *e=&plan->item[i];if(!e->move)continue;
        uint8_t raw[MAX_SYS];Node f;
        if((rc=inode(v,e->id,&f,raw)))return rc;
        if(f.size!=e->size)return IFS_FS_BUSY;
        if((rc=replace(v,&f,0,NULL,0,e->dest)))return rc;
        *moved+=e->size;
    }
    plan->done=1;
    return verify_impl(handle,token);
}
WRAP(execute_moves,(void *h,void *token,uint64_t *n),execute_impl(h,token,n))
static void release_moves(void *handle,void *token)
{
    if(!enter())return;
    Volume *v=lookup(handle);
    if(v&&v->plan&&v->plan->token==(uintptr_t)token){
        drop(v,v->plan);v->plan=NULL;
    }
    (void)leave(IFS_FS_OK);
}
static const IfsFsDefragOpsV2 defrag={
    .header={2,sizeof(defrag),IFS_FS_GROUP_DEFRAG,0,IFS_FS_DEFRAG_ALL},
    .map=extent_page,.recover=recover,.plan=plan_moves,.execute=execute_moves,
    .verify=verify_moves,.release_plan=release_moves};
