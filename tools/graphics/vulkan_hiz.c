// HiZ check: draws the same depth scenes and prints a hash of every picture and depth image, then times hidden layers.
// hz DRIVER.so OUT.ppm   (without __ANDROID__: uses the system loader)
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <dlfcn.h>
#ifdef __ANDROID__
#include <hardware/hwvulkan.h>
#endif
static const uint32_t VSC[]=
#include "vs.inc"
;static const uint32_t FSC[]=
#include "fs.inc"
;
#define CK(x) do{VkResult _r=(x);if(_r){printf("FAILED %s: %d\n",#x,_r);exit(2);}}while(0)
#define F(n) static PFN_vk##n n;
#define ALL(X) X(GetPhysicalDeviceProperties)X(GetPhysicalDeviceMemoryProperties)X(GetPhysicalDeviceFormatProperties)X(CreateDevice)X(EnumeratePhysicalDevices)X(GetDeviceProcAddr)
#define DEV(X) X(GetDeviceQueue)X(CreateImage)X(GetImageMemoryRequirements)X(AllocateMemory)X(BindImageMemory)X(CreateImageView)X(CreateBuffer)X(GetBufferMemoryRequirements)X(BindBufferMemory)X(MapMemory)X(CreateShaderModule)X(CreateDescriptorSetLayout)X(CreatePipelineLayout)X(CreateGraphicsPipelines)X(CreateCommandPool)X(AllocateCommandBuffers)X(BeginCommandBuffer)X(EndCommandBuffer)X(QueueSubmit)X(QueueWaitIdle)X(CmdPipelineBarrier)X(CmdBeginRendering)X(CmdEndRendering)X(CmdBindPipeline)X(CmdDraw)X(CmdPushConstants)X(CmdCopyImageToBuffer)X(CmdClearAttachments)X(CmdBindDescriptorSets)X(CreateSampler)X(CreateDescriptorPool)X(AllocateDescriptorSets)X(UpdateDescriptorSets)X(DeviceWaitIdle)X(DestroyImage)X(DestroyImageView)X(FreeMemory)X(DestroyPipeline)X(CmdSetViewport)X(CmdSetScissor)
ALL(F) DEV(F)
static VkDevice D;static VkPhysicalDevice PD;static VkPhysicalDeviceMemoryProperties MP;static VkQueue Q;static VkCommandBuffer C;static VkPipelineLayout PL;static VkShaderModule VM,FM;
static VkDeviceMemory mem(VkMemoryRequirements r,VkFlags want){for(uint32_t i=0;i<MP.memoryTypeCount;i++)if((r.memoryTypeBits>>i&1)&&(MP.memoryTypes[i].propertyFlags&want)==want){VkMemoryAllocateInfo a={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,0,r.size,i};VkDeviceMemory m;CK(AllocateMemory(D,&a,0,&m));return m;}printf("no memory type\n");exit(2);}
typedef struct{VkImage i;VkImageView v,dv;VkDeviceMemory m;}Img;
static Img img(VkFormat f,uint32_t w,uint32_t h,int s,VkFlags u,VkFlags asp){Img r;VkImageCreateInfo c={VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,0,0,VK_IMAGE_TYPE_2D,f,{w,h,1},1,1,s,VK_IMAGE_TILING_OPTIMAL,u,0,0,0,VK_IMAGE_LAYOUT_UNDEFINED};CK(CreateImage(D,&c,0,&r.i));VkMemoryRequirements q;GetImageMemoryRequirements(D,r.i,&q);r.m=mem(q,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);CK(BindImageMemory(D,r.i,r.m,0));
 VkImageViewCreateInfo v={VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,0,0,r.i,VK_IMAGE_VIEW_TYPE_2D,f,{0},{asp,0,1,0,1}};CK(CreateImageView(D,&v,0,&r.v));r.dv=r.v;if(asp&VK_IMAGE_ASPECT_DEPTH_BIT){v.subresourceRange.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;CK(CreateImageView(D,&v,0,&r.dv));}return r;}
static void fre(Img a){if(a.dv!=a.v)DestroyImageView(D,a.dv,0);DestroyImageView(D,a.v,0);DestroyImage(D,a.i,0);FreeMemory(D,a.m,0);}
static void bar(VkImage i,VkFlags asp,VkImageLayout o,VkImageLayout n){VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,0,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,o,n,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,i,{asp,0,1,0,1}};CmdPipelineBarrier(C,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,1,&b);}
static VkPipeline pipe(VkFormat cf,VkFormat df,int st,int s,VkCompareOp op,int write){
 VkPipelineShaderStageCreateInfo ss[2]={{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,0,0,VK_SHADER_STAGE_VERTEX_BIT,VM,"main",0},{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,0,0,VK_SHADER_STAGE_FRAGMENT_BIT,FM,"main",0}};
 VkPipelineVertexInputStateCreateInfo vi={VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia={VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,0,0,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,0};
 VkPipelineViewportStateCreateInfo vp={VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,0,0,1,0,1,0};VkPipelineRasterizationStateCreateInfo rs={VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.lineWidth=1;VkPipelineMultisampleStateCreateInfo ms={VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=s;
 VkPipelineDepthStencilStateCreateInfo ds={VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};ds.depthTestEnable=df!=0;ds.depthWriteEnable=write;ds.depthCompareOp=op;if(st){ds.stencilTestEnable=1;VkStencilOpState o={VK_STENCIL_OP_KEEP,VK_STENCIL_OP_INCREMENT_AND_WRAP,VK_STENCIL_OP_DECREMENT_AND_WRAP,VK_COMPARE_OP_ALWAYS,255,255,0};ds.front=ds.back=o;}
 VkPipelineColorBlendAttachmentState ca={0};ca.colorWriteMask=15;VkPipelineColorBlendStateCreateInfo cb={VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cb.attachmentCount=1;cb.pAttachments=&ca;VkDynamicState dy[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};VkPipelineDynamicStateCreateInfo di={VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,0,0,2,dy};
 VkPipelineRenderingCreateInfo ri={VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,0,0,1,&cf,df,st?df:0};VkGraphicsPipelineCreateInfo g={VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,&ri,0,2,ss,&vi,&ia,0,&vp,&rs,&ms,&ds,&cb,&di,PL,0,0,0,0};VkPipeline p;CK(CreateGraphicsPipelines(D,0,1,&g,0,&p));return p;}
typedef struct{int mode;float z,zs;int seed;}PC;
static void draw(VkPipeline p,PC c,int n){CmdBindPipeline(C,VK_PIPELINE_BIND_POINT_GRAPHICS,p);CmdPushConstants(C,PL,VK_SHADER_STAGE_ALL_GRAPHICS,0,16,&c);CmdDraw(C,3,n,0,0);}
static void begin(uint32_t w,uint32_t h,Img*c,Img*r,Img*d,int st,int load,float cz){VkRenderingAttachmentInfo ca={VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,0,c->v,VK_IMAGE_LAYOUT_GENERAL},da={VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};ca.loadOp=load?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_CLEAR;if(r){ca.resolveMode=VK_RESOLVE_MODE_AVERAGE_BIT;ca.resolveImageView=r->v;ca.resolveImageLayout=VK_IMAGE_LAYOUT_GENERAL;}
 if(d){da.imageView=d->v;da.imageLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;da.loadOp=ca.loadOp;da.clearValue.depthStencil.depth=cz;}
 VkRenderingInfo i={VK_STRUCTURE_TYPE_RENDERING_INFO,0,0,{{0,0},{w,h}},1,0,1,&ca,d?&da:0,d&&st?&da:0};CmdBeginRendering(C,&i);VkViewport v={0,0,(float)w,(float)h,0,1};VkRect2D s={{0,0},{w,h}};CmdSetViewport(C,0,1,&v);CmdSetScissor(C,0,1,&s);}
static void start(void){VkCommandBufferBeginInfo b={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(BeginCommandBuffer(C,&b));}
static double go(void){CK(EndCommandBuffer(C));struct timespec a,b;VkSubmitInfo s={VK_STRUCTURE_TYPE_SUBMIT_INFO};s.commandBufferCount=1;s.pCommandBuffers=&C;clock_gettime(CLOCK_MONOTONIC,&a);CK(QueueSubmit(Q,1,&s,0));CK(QueueWaitIdle(Q));clock_gettime(CLOCK_MONOTONIC,&b);return (b.tv_sec-a.tv_sec)*1e3+(b.tv_nsec-a.tv_nsec)/1e6;}
static uint64_t hash(const void*p,size_t n){const uint32_t*q=p;uint64_t h=1469598103934665603ULL;for(size_t i=0;i<n/4;i++)h=(h^q[i])*1099511628211ULL;return h;}
int main(int ac,char**av){
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,0,"hz",1,0,0,VK_API_VERSION_1_3};VkInstanceCreateInfo ic={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,0,0,&ai,0,0,0,0};VkInstance I;PFN_vkGetInstanceProcAddr gi;if(ac<3)return 2;setvbuf(stdout,0,_IOLBF,0);
#ifdef __ANDROID__
 void*l=dlopen(av[1],RTLD_NOW|RTLD_LOCAL);if(!l)return printf("dlopen: %s\n",dlerror()),2;hw_module_t*m=dlsym(l,HAL_MODULE_INFO_SYM_AS_STR);if(!m)return printf("no HMI\n"),2;hwvulkan_device_t*hd;if(m->methods->open(m,HWVULKAN_DEVICE_0,(hw_device_t**)&hd))return printf("open failed\n"),2;gi=hd->GetInstanceProcAddr;CK(hd->CreateInstance(&ic,0,&I));
#else
 void*l=dlopen("libvulkan.so.1",RTLD_NOW);gi=(PFN_vkGetInstanceProcAddr)dlsym(l,"vkGetInstanceProcAddr");CK(((PFN_vkCreateInstance)gi(0,"vkCreateInstance"))(&ic,0,&I));
#endif
#define LI(n) n=(PFN_vk##n)gi(I,"vk" #n);
#define LD(n) n=(PFN_vk##n)GetDeviceProcAddr(D,"vk" #n);if(!n){printf("missing " #n "\n");return 2;}
 ALL(LI) uint32_t n=1;VkResult er=EnumeratePhysicalDevices(I,&n,&PD);if(er<0||!n)return printf("no device\n"),2;VkPhysicalDeviceProperties pp;GetPhysicalDeviceProperties(PD,&pp);printf("device: %s\n",pp.deviceName);GetPhysicalDeviceMemoryProperties(PD,&MP);
 float one=1;VkDeviceQueueCreateInfo qc={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,0,0,0,1,&one};VkPhysicalDeviceDynamicRenderingFeatures dr={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,0,1};VkDeviceCreateInfo dc={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&dr,0,1,&qc,0,0,0,0,0};CK(CreateDevice(PD,&dc,0,&D));DEV(LD) GetDeviceQueue(D,0,0,&Q);
 VkShaderModuleCreateInfo sm={VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,0,0,sizeof VSC,VSC};CK(CreateShaderModule(D,&sm,0,&VM));sm.codeSize=sizeof FSC;sm.pCode=FSC;CK(CreateShaderModule(D,&sm,0,&FM));
 VkDescriptorSetLayoutBinding lb={0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,0};VkDescriptorSetLayoutCreateInfo lc={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,0,0,1,&lb};VkDescriptorSetLayout SL;CK(CreateDescriptorSetLayout(D,&lc,0,&SL));VkPushConstantRange pr={VK_SHADER_STAGE_ALL_GRAPHICS,0,16};VkPipelineLayoutCreateInfo pc={VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,0,0,1,&SL,1,&pr};CK(CreatePipelineLayout(D,&pc,0,&PL));
 VkDescriptorPoolSize ps={VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,64};VkDescriptorPoolCreateInfo dp={VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,0,0,64,1,&ps};VkDescriptorPool DP;CK(CreateDescriptorPool(D,&dp,0,&DP));VkSamplerCreateInfo si={VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;VkSampler S;CK(CreateSampler(D,&si,0,&S));
 VkCommandPoolCreateInfo cp={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,0,VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,0};VkCommandPool CP;CK(CreateCommandPool(D,&cp,0,&CP));VkCommandBufferAllocateInfo cg={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,0,CP,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};CK(AllocateCommandBuffers(D,&cg,&C));
 VkBufferCreateInfo bc={VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,0,0,4u*4096*2200,VK_BUFFER_USAGE_TRANSFER_DST_BIT,0,0,0};VkBuffer B;CK(CreateBuffer(D,&bc,0,&B));VkMemoryRequirements br;GetBufferMemoryRequirements(D,B,&br);VkDeviceMemory BM=mem(br,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_HOST_CACHED_BIT);CK(BindBufferMemory(D,B,BM,0));void*map;CK(MapMemory(D,BM,0,VK_WHOLE_SIZE,0,&map));void*loc=malloc(bc.size);
 static const struct{VkFormat f;const char*n;int st,bpp;}fm[]={{VK_FORMAT_D16_UNORM,"D16",0,2},{VK_FORMAT_D32_SFLOAT,"D32",0,4},{VK_FORMAT_D32_SFLOAT_S8_UINT,"D32S8",1,4},{VK_FORMAT_D16_UNORM_S8_UINT,"D16S8",1,2}};static const uint32_t sz[][2]={{1280,720},{1920,1080},{333,517},{2048,2048}};const VkFormat CF=VK_FORMAT_R8G8B8A8_UNORM;const VkFlags CA=VK_IMAGE_ASPECT_COLOR_BIT;
 for(int f=0;f<4;f++){VkFormatProperties fp;GetPhysicalDeviceFormatProperties(PD,fm[f].f,&fp);if(!(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)){printf("%s not supported\n",fm[f].n);continue;}
  for(int s=1;s<=4;s*=4)for(int k=0;k<4;k++){uint32_t w=sz[k][0],h=sz[k][1];VkFlags da=VK_IMAGE_ASPECT_DEPTH_BIT|(fm[f].st?VK_IMAGE_ASPECT_STENCIL_BIT:0);
   Img c=img(CF,w,h,1,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,CA),mc=c,d=img(fm[f].f,w,h,s,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|(s==1?VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT:0),da),o=img(CF,w,h,1,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,CA);if(s>1)mc=img(CF,w,h,s,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,CA);Img*rs=s>1?&c:0;
   VkPipeline less=pipe(CF,fm[f].f,fm[f].st,s,VK_COMPARE_OP_LESS,1),gr=pipe(CF,fm[f].f,fm[f].st,s,VK_COMPARE_OP_GREATER_OR_EQUAL,1),eq=pipe(CF,fm[f].f,fm[f].st,s,VK_COMPARE_OP_LESS_OR_EQUAL,0),show=pipe(CF,0,0,1,VK_COMPARE_OP_ALWAYS,0);
   uint64_t H[4]={0};for(int pass=0;pass<2;pass++){start();VkImageLayout U=VK_IMAGE_LAYOUT_UNDEFINED,G=VK_IMAGE_LAYOUT_GENERAL,DA=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;bar(c.i,CA,U,G);if(s>1)bar(mc.i,CA,U,G);bar(o.i,CA,U,G);bar(d.i,da,U,DA);
    begin(w,h,&mc,rs,&d,fm[f].st,0,pass?0.0f:1.0f);draw(pass?gr:less,(PC){0,0,0,k+1+pass*7},600);
    VkClearAttachment ct={da,0,{.depthStencil={pass?0.25f:0.75f,3}}};VkClearRect cr={{{(int)w/5,(int)h/7},{w/3,h/2}},0,1};CmdClearAttachments(C,1,&ct,1,&cr);draw(pass?gr:less,(PC){0,0,0,k+20},300);CmdEndRendering(C);
    bar(d.i,da,DA,DA);begin(w,h,&mc,rs,&d,fm[f].st,1,0);draw(gr,(PC){0,0,0,k+40},40);draw(eq,(PC){0,0,0,k+60},200);draw(less,(PC){0,0,0,k+80},200);CmdEndRendering(C);
    if(s==1){bar(d.i,da,DA,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);VkDescriptorSet ss;if(1){VkDescriptorSetAllocateInfo a={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,0,DP,1,&SL};CK(AllocateDescriptorSets(D,&a,&ss));VkDescriptorImageInfo ii={S,d.dv,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};VkWriteDescriptorSet wd={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,0,ss,0,0,1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,&ii,0,0};UpdateDescriptorSets(D,1,&wd,0,0);}
     CmdBindDescriptorSets(C,VK_PIPELINE_BIND_POINT_GRAPHICS,PL,0,1,&ss,0,0);begin(w,h,&o,0,0,0,0,0);draw(show,(PC){2,0,0,0},1);CmdEndRendering(C);}
    bar(c.i,CA,G,G);bar(o.i,CA,G,G);if(s==1)bar(d.i,da,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);VkBufferImageCopy r={0,0,0,{CA,0,0,1},{0,0,0},{w,h,1}};CmdCopyImageToBuffer(C,c.i,G,B,1,&r);
    size_t cs=(size_t)w*h*4,ds=(size_t)w*h*fm[f].bpp;if(s==1){r.bufferOffset=cs;r.imageSubresource.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;/* fits for every size below */}go();memcpy(loc,map,cs);H[0]^=hash(loc,cs)*(pass+1);if(k==0&&s==1&&f==1&&!pass){FILE*q=fopen(av[2],"wb");if(q){fprintf(q,"P6\n%u %u\n255\n",w,h);for(size_t i=0;i<cs;i+=4)fwrite((char*)loc+i,1,3,q);fclose(q);}}
    if(s==1){start();r.bufferOffset=0;r.imageSubresource.aspectMask=CA;CmdCopyImageToBuffer(C,o.i,G,B,1,&r);go();memcpy(loc,map,cs);H[1]^=hash(loc,cs)*(pass+1);start();r.imageSubresource.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;CmdCopyImageToBuffer(C,d.i,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,B,1,&r);go();memcpy(loc,map,ds);H[2]^=hash(loc,ds)*(pass+1);
     if(fm[f].st){start();r.imageSubresource.aspectMask=VK_IMAGE_ASPECT_STENCIL_BIT;CmdCopyImageToBuffer(C,d.i,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,B,1,&r);go();memcpy(loc,map,(size_t)w*h);H[3]^=hash(loc,(size_t)w*h)*(pass+1);}}}
   printf("%-5s %dx %4ux%-4u picture %016llx sampled %016llx depth %016llx stencil %016llx\n",fm[f].n,s,w,h,(unsigned long long)H[0],(unsigned long long)H[1],(unsigned long long)H[2],(unsigned long long)H[3]);DestroyPipeline(D,less,0);DestroyPipeline(D,gr,0);DestroyPipeline(D,eq,0);DestroyPipeline(D,show,0);if(s>1)fre(mc);fre(c);fre(d);fre(o);}}
 uint32_t w=1920,h=1080;Img c=img(CF,w,h,1,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,CA),d=img(VK_FORMAT_D32_SFLOAT,w,h,1,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);VkPipeline less=pipe(CF,VK_FORMAT_D32_SFLOAT,0,1,VK_COMPARE_OP_LESS,1);
 for(int hid=1;hid>=0;hid--){double best=1e9,sum=0;for(int i=0;i<20;i++){start();bar(c.i,CA,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL);bar(d.i,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);begin(w,h,&c,0,&d,0,0,1);draw(less,(PC){1,hid?0.1f:0.9f,hid?0.001f:-0.001f,0},500);CmdEndRendering(C);double t=go();sum+=t;if(t<best)best=t;}printf("time 500 %s layers 1080p: best %.2f ms, average %.2f ms\n",hid?"hidden":"visible",best,sum/20);}
 CK(DeviceWaitIdle(D));printf("done\n");return 0;}
