/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <infiltratr/filesystem_module_v2.h>
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { BYTES=8*1024*1024, B=4096 };
static unsigned char image[BYTES],snapshot[BYTES];
static unsigned sector,writes,flushes,fail_at,objects;
static int rd(void *ctx,uint64_t at,void *p,uint32_t n)
{
    (void)ctx;
    assert(at<=BYTES&&n<=BYTES-at&&!(at%sector)&&n==sector);
    memcpy(p,image+at,n);return 0;
}
static int wr(void *ctx,uint64_t at,const void *p,uint32_t n)
{
    (void)ctx;
    assert(at<=BYTES&&n<=BYTES-at&&!(at%sector)&&n==sector);
    memcpy(image+at,p,n);writes++;return 0;
}
static int sync_disk(void *ctx){(void)ctx;return ++flushes==fail_at?-1:0;}
static void *take(void *c,size_t n){(void)c;void *p=malloc(n);if(p)objects++;return p;}
static void give(void *c,void *p){(void)c;assert(p&&objects);objects--;free(p);}
int main(int argc,char **argv)
{
    assert(argc==2);
    void *lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);assert(lib);
    IfsFsModuleApiEntryV2 entry;*(void **)(&entry)=dlsym(lib,IFS_FS_COMMON_EXPORT_V2);assert(entry);
    const IfsFsModuleApiV2 *api=entry();assert(ifs_fs_api_v2_valid(api,"omfs"));
    const IfsFsCoreOpsV2 *c=(const void *)ifs_fs_group_v2(api,IFS_FS_GROUP_CORE);
    const IfsFsVolumeOpsV2 *v=(const void *)ifs_fs_group_v2(api,IFS_FS_GROUP_VOLUME);
    const IfsFsDefragOpsV2 *d=(const void *)ifs_fs_group_v2(api,IFS_FS_GROUP_DEFRAG);
    assert(c&&v&&d&&d->header.capabilities==IFS_FS_DEFRAG_ALL);
    unsigned char in[B*3+9]={0},out[sizeof(in)];
    for(unsigned i=0;i<sizeof(in);i++)in[i]=(i*73+3)%251;
    for(sector=512;sector<=B;sector*=8){
        IfsFsHostRuntimeV2 h={.abi_version=2,.structure_bytes=sizeof(h),
            .capabilities=IFS_FS_HOST_EXCLUSIVE|IFS_FS_HOST_DURABLE,
            .volume_bytes=BYTES,.logical_sector_bytes=sector,.physical_sector_bytes=sector,
            .maximum_transfer_bytes=sector,.read_at=rd,.write_at=wr,.flush=sync_disk,.allocate=take,.release=give};
        IfsFsVolumeInfoV2 info={.structure_bytes=sizeof(info)};
        assert(v->format(&h,1,"OMFS-Test",0)==0);
        unsigned sys=sector==B?4096u:2048u;
        assert(!image[284]&&!image[285]&&image[286]==sys/256&&!image[287]);
        assert(!memcmp(image+B,image+2*B,sys));
        assert(!memcmp(image+3*B,image+4*B,sys));
        void *s=NULL,*other=NULL;
        assert(c->mount(&h,&s,&info)==0);
        assert(c->mount(&h,&other,&info)==IFS_FS_BUSY&&!other);
        assert(v->format(&h,1,"refuse",0)==IFS_FS_BUSY);
        assert(c->create(s,"/a",IFS_FS_ENTRY_FILE)==0&&c->create(s,"/b",IFS_FS_ENTRY_FILE)==0);
        assert(c->create(s,"/a",IFS_FS_ENTRY_FILE)==IFS_FS_EXISTS);
        assert(c->write(s,"/a",0,in,B)==0&&c->write(s,"/b",0,in,B)==0);
        assert(c->write(s,"/a",B,in+B,sizeof(in)-B)==0);
        IfsFsExtentV2 ext[4];uint32_t n=0;
        assert(d->map(s,"/a",0,ext,4,&n)==0&&n==2);
        assert(c->unmount(s)==0&&!objects);
        memcpy(snapshot,image,BYTES);
        for(unsigned policy=0;policy<=10;policy+=10)for(unsigned barrier=1;barrier<=4;barrier++){
            memcpy(image,snapshot,BYTES);assert(c->mount(&h,&s,&info)==0);
            unsigned prior=writes;
            void *plan=NULL;assert(!d->plan(s,"/",policy,&plan)&&plan&&writes==prior);
            assert(c->write(s,"/b",0,in,1)==IFS_FS_BUSY);
            fail_at=flushes+barrier;
            uint64_t moved=0;assert(d->execute(s,plan,&moved)==IFS_FS_IO_ERROR);
            d->release_plan(s,plan);
            assert(c->unmount(s)==(barrier==1?0:IFS_FS_IO_ERROR)&&!objects);
            fail_at=0;
            assert(c->mount(&h,&s,&info)==0);
            uint64_t fixed=0;
            assert(d->recover(s,0,&fixed)==0&&fixed==(unsigned)(barrier==2||barrier==3));
            prior=writes;assert(d->recover(s,0,&fixed)==0&&!fixed&&prior==writes);
            assert(!c->read(s,"/a",0,out,sizeof(out))&&!memcmp(out,in,sizeof(in)));
            assert(!c->read(s,"/b",0,out,B)&&!memcmp(out,in,B));
            assert(!d->plan(s,"/",policy,&plan)&&!d->execute(s,plan,&moved)&&!d->verify(s,plan));
            d->release_plan(s,plan);
            assert(!d->map(s,"/a",0,ext,4,&n)&&n==1&&ext[0].length==sizeof(in));
            assert(c->unmount(s)==0&&!objects);
        }
        /* Preserve system block size, bucket placement and mirrored
         * records when reopened on the other supported device geometry. */
        memcpy(image,snapshot,BYTES);
        const unsigned original=sector;
        sector=original==B?512u:B;
        h.logical_sector_bytes=h.physical_sector_bytes=h.maximum_transfer_bytes=sector;
        assert(!c->mount(&h,&s,&info));
        assert(!c->rename(s,"/a","/migrated-file"));
        assert(!c->unmount(s)&&!objects);
        h.logical_sector_bytes=h.physical_sector_bytes=h.maximum_transfer_bytes=sector=original;
        assert(!c->mount(&h,&s,&info));
        assert(!c->read(s,"/migrated-file",0,out,sizeof out)&&!memcmp(in,out,sizeof in));
        assert(!c->unmount(s)&&!objects);
        /* Corrupt a mirror, then add an allocation with no owner. */
        memcpy(image,snapshot,BYTES);image[B*4+sys-1]^=1;
        unsigned prior=writes;
        assert(c->mount(&h,&s,&info)!=0&&!s&&!objects&&prior==writes);
        memcpy(image,snapshot,BYTES);image[B*5+32]|=1;
        assert(c->mount(&h,&s,&info)!=0&&!s&&!objects&&prior==writes);
        printf("OMFS sector=%u mirror selection, 8 interruptions, remount and corruption PASS\n",sector);
    }
    dlclose(lib);return 0;
}
