/* SPDX-License-Identifier: GPL-3.0-or-later
 * Native two-copy OMFS profile. All addresses are partition-relative. */
enum { OB=4096, OSYS=2048, OD=3, OMAP=5, OMAX=4096,
       ORUNS=(OSYS-EXT_START-16)/16-1, OBUCKETS=(OSYS-DIR_START)/8 };
#define OMIN (UINT64_C(8)<<20)
#define OLIMIT (UINT64_C(64)<<30)
static void put32(uint8_t *p,uint32_t x)
{for(unsigned i=0;i<4;i++)p[3-i]=(uint8_t)(x>>(8*i));}
static void put64(uint8_t *p,uint64_t x)
{put32(p,(uint32_t)(x>>32));put32(p+4,(uint32_t)x);}
static void seal(uint8_t *p,uint64_t id,uint8_t type)
{
    put64(p,id);put32(p+8,OSYS-HEADER);
    uint16_t crc=crc16(p+HEADER,OSYS-HEADER);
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
        .flags=IFS_FS_FORMAT_ACCEPTS_LABEL,.exact_block_bytes=OB,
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
    const uint64_t maps=(v.blocks+OB*8-1)/(OB*8),first=OMAP+maps;
    if(cancel(&v))return IFS_FS_BUSY;
    uint8_t raw[OB]={0};
    int rc=store_bytes(&v,0,raw,OB);
    if(rc||(rc=durable(&v)))return rc;
    put64(raw+32,v.blocks);put64(raw+40,OD);put64(raw+48,OMAP);
    put32(raw+56,OB);put32(raw+60,1);put64(raw+64,2);copy(raw+72,name,n);
    seal(raw,1,'s');
    for(unsigned i=1;i<3;i++)if((rc=store_bytes(&v,i*OB,raw,OB)))return rc;
    zero(raw,OB);put64(raw+24,NONE);put64(raw+32,NONE);
    raw[83]='D';put32(raw+84,1);put64(raw+408,OSYS);
    for(unsigned i=DIR_START;i<OSYS;i++)raw[i]=255;
    seal(raw,OD,'e');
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
    put32(raw+272,0xc2993d87u);put32(raw+276,OB);put32(raw+280,2);put32(raw+284,OSYS);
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
static const IfsFsDefragOpsV2 defrag={
    .header={2,sizeof(defrag),IFS_FS_GROUP_DEFRAG,0,IFS_FS_DEFRAG_MAP},.map=extent_page};
