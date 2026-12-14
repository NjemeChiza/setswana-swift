#include <cmath>
// Persistent S26 worker. Each request contains only the current PCM window.
// stdout is reserved for the framed response. Never log PCM, features or text.
#include "QnnInterface.h"
#include "HTP/QnnHtpDevice.h"
#include "swift_large_frontend.hpp"
#include <sys/prctl.h>
#include <signal.h>
#include "System/QnnSystemInterface.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dlfcn.h>
#include <dirent.h>
#include <set>
#include <atomic>
#include <thread>
#include <arm_neon.h>
using namespace std;
// Preserve first-index tie breaking in greedy selection.
static int fastArgmax(const uint16_t *x){
    constexpr int size=51866, stop=size/8*8;
    auto m=vdupq_n_u16(0);
    for(int i=0;i<stop;i+=8)m=vmaxq_u16(m,vld1q_u16(x+i));
    auto best=vmaxvq_u16(m);
    for(int i=stop;i<size;i++)best=max(best,x[i]);
    auto target=vdupq_n_u16(best);
    int i=0;
    for(;i<stop;i+=8)if(vmaxvq_u16(vceqq_u16(target,vld1q_u16(x+i))))break;
    while(i<size && x[i]!=best)i++;
    return i;
}
using Clock = chrono::steady_clock;
static double since(Clock::time_point t){return chrono::duration<double,milli>(Clock::now()-t).count();}
#define CHECK(x) do { auto code=(x); if(code!=QNN_SUCCESS){fprintf(stderr,"FAIL L%d %s rc=%llu\n",__LINE__,#x,(unsigned long long)code); _exit(9);} } while(0)
#define VERIFY(x) do { if(!(x)){fprintf(stderr,"Invalid L%d %s\n",__LINE__,#x); _exit(10);} } while(0)
static QNN_INTERFACE_VER_TYPE api;
static QNN_SYSTEM_INTERFACE_VER_TYPE sys;
static Qnn_BackendHandle_t backend;
static Qnn_DeviceHandle_t device;
static Qnn_ProfileHandle_t prof;
// Short client-scoped HTP request. Never hold a vote between phrases or enable RPC polling.
static void requestPerformance(uint32_t &id, bool enable, bool fast=false){
    QnnDevice_Infrastructure_t infra=nullptr;
    CHECK(api.deviceGetInfrastructure(&infra));
    VERIFY(infra && infra->infraType==QNN_HTP_DEVICE_INFRASTRUCTURE_TYPE_PERF);
    const auto &perf=infra->perfInfra;
    if(!enable){
        CHECK(perf.destroyPowerConfigId(id));
        id=0;
        return;
    }
    CHECK(perf.createPowerConfigId(0,0,&id));
    VERIFY(id);
    QnnHtpPerfInfrastructure_PowerConfig_t config{};
    config.option=QNN_HTP_PERF_INFRASTRUCTURE_POWER_CONFIGOPTION_DCVS_V3;
    auto &v=config.dcvsV3Config;
    v.contextId=id;
    v.setDcvsEnable=1;
    v.dcvsEnable=0;
    v.powerMode=QNN_HTP_PERF_INFRASTRUCTURE_POWERMODE_PERFORMANCE_MODE;
    v.setBusParams=v.setCoreParams=1;
    v.setSleepLatency=fast ? 1 : 0;
    v.sleepLatency=40;
    const auto level=fast ? DCVS_VOLTAGE_VCORNER_MAX_VOLTAGE_CORNER : DCVS_VOLTAGE_VCORNER_NOM;
    v.busVoltageCornerMin=v.busVoltageCornerTarget=v.busVoltageCornerMax=level;
    v.coreVoltageCornerMin=v.coreVoltageCornerTarget=v.coreVoltageCornerMax=level;
    const QnnHtpPerfInfrastructure_PowerConfig_t *votes[]={&config,nullptr};
    CHECK(perf.setPowerConfig(id,votes));
}
static bool shared;
static void* (*allocRpc)(int,unsigned,int);
static int (*fdRpc)(void*);
static long field(const char *path,const char *key) {
    auto *f=fopen(path,"r"); if(!f)return -1;
    long value=-1; char line[512];
    while(fgets(line,sizeof line,f)) if(sscanf(line,key,&value)==1)break;
    fclose(f); return value;
}
struct Buffer {
    void *ptr=nullptr;
    uint32_t size=0;
    map<Qnn_ContextHandle_t,Qnn_MemHandle_t> handles;
};
static map<string,Buffer> pool;
static bool ping;
static string key(string s,bool odd){
    if(odd && ping){
        if(s.find("past_")==0)return "present_"+s.substr(5);
        if(s.find("present_")==0)return "past_"+s.substr(8);
    }
    return s;
}
template<class T> void bindTensor(T &v,Qnn_ContextHandle_t ctx,bool odd){
    uint32_t packed=uint32_t(v.dataType)&255u;
    uint32_t bytes=10*(packed>>4)+(packed&15);
    VERIFY(bytes==8 || bytes==16 || bytes==32);
    bytes/=8;
    for(unsigned j=0;j<v.rank;j++) bytes*=v.dimensions[j];
    string k=key(v.name,odd);
    if(k.find("cross_")==0 && v.type==QNN_TENSOR_TYPE_APP_READ)k="enc-"+k; auto &b=pool[k];
    if(!b.ptr){
        b.size=bytes;
        b.ptr=shared?allocRpc(25,1,bytes):malloc(bytes);
        VERIFY(b.ptr);
        memset(b.ptr,0,bytes);

    }
    VERIFY(b.size==bytes);
    if(!shared){
        v.memType=QNN_TENSORMEMTYPE_RAW;
        v.clientBuf={b.ptr,bytes};
    }else{
        auto &h=b.handles[ctx];
        if(!h){
            Qnn_MemDescriptor_t desc=QNN_MEM_DESCRIPTOR_INIT;
            desc.memShape={v.rank,v.dimensions,nullptr};
            desc.dataType=v.dataType;
            desc.memType=QNN_MEM_TYPE_ION;
            desc.ionInfo.fd=fdRpc(b.ptr);
            VERIFY(desc.ionInfo.fd>=0);
            CHECK(api.memRegister(ctx,&desc,1,&h));
        }
        v.memType=QNN_TENSORMEMTYPE_MEMHANDLE;v.memHandle=h;
    }
}
static void events(const QnnProfile_EventId_t *ids,uint32_t n,int depth){
    for(uint32_t i=0;i<n;i++){
        QnnProfile_EventData_t data{};
        CHECK(api.profileGetEventData(ids[i],&data));
        printf("EVENT %d %u %u %llu %s\n",depth,data.type,data.unit,(unsigned long long)data.value,data.identifier?data.identifier:"-");
        const QnnProfile_EventId_t *subs=nullptr;uint32_t count=0;
        if(depth<5 && !api.profileGetSubEvents(ids[i],&subs,&count))events(subs,count,depth+1);
    }
}
struct Graph{
    Qnn_ContextHandle_t ctx{};
    Qnn_GraphHandle_t graph{};
    QnnSystemContext_Handle_t sc{};
    void *mapped{}; size_t len{};
    vector<Qnn_Tensor_t> in[2],out[2];
    template<class T> void tensors(T &g){
        printf("GRAPH %s %d %d\n",g.graphName,g.numGraphInputs,g.numGraphOutputs);
        CHECK(api.graphRetrieve(ctx,g.graphName,&graph));
        for(int i=0;i<2;i++){
            in[i].assign(g.graphInputs,g.graphInputs+g.numGraphInputs);
            out[i].assign(g.graphOutputs,g.graphOutputs+g.numGraphOutputs);
            for(auto *list:{&in[i],&out[i]})for(auto &t:*list){
                if(t.version==QNN_TENSOR_VERSION_1)bindTensor(t.v1,ctx,i);
                else {VERIFY(t.version==QNN_TENSOR_VERSION_2);bindTensor(t.v2,ctx,i);}
            }
        }
    }
    template<class T> void setup(T &info){
        VERIFY(info.numGraphs==1);auto &g=info.graphs[0];
        if(g.version==1)tensors(g.graphInfoV1);
        else if(g.version==2)tensors(g.graphInfoV2);
        else {VERIFY(g.version==3);tensors(g.graphInfoV3);}
    }
    void load(const char *file){
        auto t=Clock::now();
        int fd=open(file,O_RDONLY); VERIFY(fd>=0);
        struct stat st{};VERIFY(!fstat(fd,&st));len=st.st_size;
        mapped=mmap(nullptr,len,PROT_READ,MAP_PRIVATE,fd,0);close(fd);VERIFY(mapped!=MAP_FAILED);
        CHECK(sys.systemContextCreate(&sc));
        const QnnSystemContext_BinaryInfo_t *info=nullptr;
        CHECK(sys.systemContextGetMetaData(sc,mapped,len,&info));
        printf("META %s %zu %.2f\n",file,len,since(t));
        CHECK(api.contextCreateFromBinary(backend,device,nullptr,mapped,len,&ctx,nullptr));
        if(info->version==1)setup(info->contextBinaryInfoV1);
        else if(info->version==2)setup(info->contextBinaryInfoV2);
        else {VERIFY(info->version==3);setup(info->contextBinaryInfoV3);}
        madvise(mapped,len,MADV_DONTNEED);
        printf("LOAD %s %.3f\n",file,since(t));
    }
    double run(int odd,bool trace){
        auto t=Clock::now();
        CHECK(api.graphExecute(graph,in[odd].data(),in[odd].size(),out[odd].data(),out[odd].size(),trace?prof:nullptr,nullptr));
        double wall=since(t);
        if(trace){
            const QnnProfile_EventId_t *ids=nullptr;uint32_t n=0;
            CHECK(api.profileGetEvents(prof,&ids,&n));events(ids,n,0);
        }
        return wall;
    }
    void release(){
        for(auto &[name,b]:pool)if(b.handles.count(ctx))CHECK(api.memDeRegister(&b.handles.at(ctx),1));
        CHECK(api.contextFree(ctx,nullptr));CHECK(sys.systemContextFree(sc));munmap(mapped,len);
    }
};
int main(int argc,char **argv){
    VERIFY(argc==2);
    auto model=[&](const char *name){return string(argv[1])+"/"+name;};
    VERIFY(prctl(PR_SET_PDEATHSIG,SIGTERM)==0 && getppid()!=1);
    FILE* channel=fdopen(dup(STDOUT_FILENO),"wb");
    VERIFY(channel && dup2(STDERR_FILENO,STDOUT_FILENO)>=0);

    shared=true;
    a41::Frontend frontend;
    VERIFY(frontend.load(model("frontend.bin").c_str()));
    const QnnInterface_t **ifaces=nullptr;
    const QnnSystemInterface_t **systems=nullptr;
    uint32_t n=0;
    CHECK(QnnInterface_getProviders(&ifaces,&n));VERIFY(n==1);
    api=ifaces[0]->QNN_INTERFACE_VER_NAME;
    CHECK(QnnSystemInterface_getProviders(&systems,&n));VERIFY(n>0);
    sys=systems[0]->QNN_SYSTEM_INTERFACE_VER_NAME;
    Qnn_LogHandle_t logger=nullptr;
    CHECK(api.logCreate(nullptr,QNN_LOG_LEVEL_WARN,&logger));
    for(const char *lib:{"libcdsprpc.so","libQnnHtpV81Stub.so"}){
        if(!dlopen(lib,RTLD_NOW|RTLD_LOCAL))fprintf(stderr,"load %s: %s\n",lib,dlerror());
    }
    CHECK(api.backendCreate(logger,nullptr,&backend));
    CHECK(api.deviceCreate(logger,nullptr,&device));
    if(shared){
        void *rpc=dlopen("libcdsprpc.so",RTLD_NOW|RTLD_LOCAL);
        if(!rpc)fprintf(stderr,"%s\n",dlerror());
        VERIFY(rpc);
        allocRpc=(decltype(allocRpc))dlsym(rpc,"rpcmem_alloc");
        fdRpc=(decltype(fdRpc))dlsym(rpc,"rpcmem_to_fd");
        VERIFY(allocRpc && fdRpc);
    }
    Graph enc,dec;
    enc.load(model("enc38.bin").c_str());
    dec.load(model("dec38.bin").c_str());
    auto u16=[](string name){return static_cast<uint16_t*>(pool.at(name).ptr);};
    struct Format { int width; double scale; int offset; };
    auto specs=[](vector<Qnn_Tensor_t>& v){
        map<string,Format> result;
        for(auto &t:v){
            VERIFY(t.version==QNN_TENSOR_VERSION_2);
            auto &s=t.v2;
            if(s.dataType==QNN_DATATYPE_INT_32)continue;
            VERIFY(s.dataType==QNN_DATATYPE_UFIXED_POINT_16 || s.dataType==QNN_DATATYPE_UFIXED_POINT_8);
            VERIFY(s.quantizeParams.quantizationEncoding==QNN_QUANTIZATION_ENCODING_SCALE_OFFSET);
            auto q=s.quantizeParams.scaleOffsetEncoding;
            result[s.name]={s.dataType==QNN_DATATYPE_UFIXED_POINT_16?2:1,q.scale,q.offset};
        }
        return result;
    };
    auto cross=specs(enc.out[0]),input=specs(dec.in[0]),output=specs(dec.out[0]);
    const unsigned steps=1500;
    const unsigned entries=6*steps;
    VERIFY(pool.at("logits").size==51866*2 && pool.at("alignment").size==entries*2);
    VERIFY(pool.at("mask").size==400 && input.at("mask").offset==-65535);
    VERIFY(pool.at("features").size==128*2*steps*2);
    printf("FRAMES %u\n",steps);
    vector<int> ids;
    FILE *f=fopen(model("languages.i32").c_str(),"rb");VERIFY(f);
    int id;
    while(fread(&id,4,1,f)==1){VERIFY(id>=0 && id<51866);ids.push_back(id);}
    fclose(f);VERIFY(ids.size()>=99 && is_sorted(ids.begin(),ids.end()));
    struct Bridge {string from,to;Format a,b;vector<uint16_t> lut;};
    vector<Bridge> before,after;
    FILE *scale=fopen(model("bridge.txt").c_str(),"r");VERIFY(scale);
    auto mapped=[](int j,Format a,Format b){
        return int(nearbyint(clamp((j+a.offset)*a.scale/b.scale-b.offset,0.,b.width==2?65535.:255.)));
    };
    for(auto &[dest,b]:input){
        if(dest=="mask")continue;
        bool audio=dest.find("cross_")==0;
        string from=audio?"enc-"+dest:"present_"+dest.substr(5);
        auto a=audio?cross.at(dest):output.at(from);
        VERIFY(pool.at(from).size/a.width==pool.at(dest).size/b.width);
        Format mid=a;
        if(audio){
            char name[80];mid.width=2;
            VERIFY(fscanf(scale,"%79s %lf %d",name,&mid.scale,&mid.offset)==3 && dest==name);
        }
        Bridge x{from,dest,a,b,{}};
        if(a.width!=b.width || a.offset!=b.offset || a.scale!=b.scale || (audio && mid.scale!=a.scale)){
            x.lut.resize(a.width==2?65536:256);
            for(unsigned j=0;j<x.lut.size();j++)x.lut[j]=mapped(mapped(j,a,mid),mid,b);
        }
        if(ping && !audio)VERIFY(x.lut.empty());
        (audio?before:after).push_back(std::move(x));
    }
    fclose(scale);
    auto transfer=[](const Bridge &x){
        auto &p=pool.at(x.from),&q=pool.at(x.to);
        if(x.lut.empty()){memcpy(q.ptr,p.ptr,q.size);return;}
        auto *s=(uint16_t*)p.ptr; auto *u=(uint8_t*)p.ptr;
        auto *d=(uint16_t*)q.ptr; auto *v=(uint8_t*)q.ptr;
        auto table=x.lut.data();
        if(x.a.width==2 && x.b.width==2){
            for(unsigned j=0;j<p.size/2;j++)d[j]=table[s[j]];
        }else if(x.a.width==2){
            for(unsigned j=0;j<p.size/2;j++)v[j]=table[s[j]];
        }else if(x.b.width==1){
            for(unsigned j=0;j<p.size;j++)v[j]=table[u[j]];
        }else for(unsigned j=0;j<p.size;j++)d[j]=table[u[j]];
    };
    VERIFY(before.size()==8);
    const uint32_t ready=0x3147524c;
    VERIFY(fwrite(&ready,4,1,channel)==1 && fflush(channel)==0);
    for(;;){
        int32_t count=0;
        if(fread(&count,4,1,stdin)!=1 || count==0)break;
        bool fast=(count & (1<<20))!=0;
        bool nominal=(count & (1<<21))!=0;
        count &= ~((1<<20)|(1<<21));
        VERIFY(count>=320 && count<=480000);
        const long avail=field("/proc/meminfo","MemAvailable: %ld");
        if(avail>=0 && avail<1250000)_exit(77);
        vector<int16_t> pcm(count);
        VERIFY(fread(pcm.data(),2,count,stdin)==size_t(count));
        VERIFY(frontend.encode(pcm.data(),count,u16("features")));
        for(auto &x:after){
            auto &p=pool.at(x.to);
            if(x.b.width==1)memset(p.ptr,-x.b.offset,p.size);
            else fill_n(u16(x.to),p.size/2,uint16_t(-x.b.offset));
        }
        uint32_t vote=0;
        if(fast || nominal)requestPerformance(vote,true,fast);
        enc.run(0,false);
        for(auto &x:before)transfer(x);
        vector<uint16_t> alignment;
        alignment.reserve(199*entries);
        int token=50258;
        vector<int> tokens{token};
        for(int i=0;i<199;i++){
            *static_cast<int*>(pool.at("ids").ptr)=token;
            *static_cast<int*>(pool.at("position").ptr)=i;
            auto m=u16("mask");fill(m,m+199-i,0);fill(m+199-i,m+200,65535);
            dec.run(0,false);
            auto z=u16("logits");
            if(i==0){
                token=ids[0];for(auto l:ids)if(z[l]>z[token])token=l;
            }else if(i==1)token=50360;
            else if(i==2)token=50364;
            else{
                if(i==3)z[220]=z[50257]=0;
                token=fastArgmax(z);
                auto a=u16("alignment");
                alignment.insert(alignment.end(),a,a+entries);
            }
            tokens.push_back(token);
            if(token==50257)break;
            for(auto &x:after)transfer(x);
        }
        if(vote)requestPerformance(vote,false);
        uint32_t n=tokens.size();
        VERIFY(n>=5 && n<=200 && alignment.size()==(n-4)*entries);
        VERIFY(fwrite(&n,4,1,channel)==1 &&
            fwrite(tokens.data(),4,n,channel)==n &&
            fwrite(alignment.data(),2,alignment.size(),channel)==alignment.size() &&
            fflush(channel)==0);
    }
    dec.release();enc.release();
    CHECK(api.deviceFree(device));CHECK(api.backendFree(backend));
    if(logger)CHECK(api.logFree(logger));
    return 0;
}
