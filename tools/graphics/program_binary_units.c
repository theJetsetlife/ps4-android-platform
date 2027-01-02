// Does a program loaded from a saved binary draw with the slots the app sets? Own program, no game.
#define EGL_EGLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <stdio.h>
#include <stdlib.h>
static GLuint sh(GLenum t,const char*s){GLuint x=glCreateShader(t);glShaderSource(x,1,&s,0);glCompileShader(x);return x;}
static const char*V="#version 300 es\nuniform highp sampler2D H;out float h;void main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);h=textureLod(H,vec2(.5),0.).x;gl_Position=vec4(p*2.-1.,0,1);}";
static const char*F="#version 300 es\nprecision highp float;uniform sampler2D T;in float h;out vec4 o;void main(){o=vec4(h,texture(T,vec2(.5)).x,0,1);}";
static void E(const char*w);static int px(const char*w,GLuint p){E("before px");unsigned char c[4];glUseProgram(p);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(4,4,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);int ok=c[0]>98&&c[0]<106&&c[1]>200&&c[1]<208;GLint a,b;glGetUniformiv(p,glGetUniformLocation(p,"H"),&a);glGetUniformiv(p,glGetUniformLocation(p,"T"),&b);printf("%-58s H=%d T=%d  height %3d (want 102) color %3d (want 204) %s\n",w,a,b,c[0],c[1],ok?"ok":"WRONG");return !ok;}
static void E(const char*w){GLenum e=glGetError();if(e)printf("   >> %s: error %x\n",w,e);}
static void set(GLuint p,int h,int t){E("before");glUseProgram(p);E("glUseProgram");int a=glGetUniformLocation(p,"H"),b=glGetUniformLocation(p,"T");glUniform1i(a,h);E("glUniform1i H");glUniform1i(b,t);E("glUniform1i T");int x=-9,y=-9;glGetUniformiv(p,a,&x);glGetUniformiv(p,b,&y);printf("   set loc %d=%d loc %d=%d, reads back %d %d\n",a,h,b,t,x,y);}
static GLuint copy(GLuint p){GLint L;GLenum f;glGetProgramiv(p,GL_PROGRAM_BINARY_LENGTH,&L);void*b=malloc(L);glGetProgramBinary(p,L,&L,&f,b);GLuint q=glCreateProgram();glProgramBinary(q,f,b,L);free(b);return q;}
int main(){EGLDisplay d;
#ifndef __ANDROID__
 d=eglGetPlatformDisplay(0x31DD,EGL_DEFAULT_DISPLAY,0);
#else
 d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
#endif
 EGLConfig c;EGLint n=0;const EGLint ca[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_NONE},xa[]={EGL_CONTEXT_MAJOR_VERSION,3,EGL_CONTEXT_MINOR_VERSION,2,EGL_NONE},pa[]={EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};
 eglInitialize(d,0,0);eglChooseConfig(d,ca,&c,1,&n);EGLContext x=eglCreateContext(d,c,0,xa);EGLSurface s=eglCreatePbufferSurface(d,c,pa);if(!eglMakeCurrent(d,s,s,x))return 1;printf("%s | %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
 GLuint t[2];glGenTextures(2,t);float v[2]={0.4f,0.8f};for(int i=0;i<2;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,t[i]);glTexStorage2D(GL_TEXTURE_2D,1,GL_R32F,1,1);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,1,1,GL_RED,GL_FLOAT,v+i);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);}
 GLuint p=glCreateProgram();glAttachShader(p,sh(GL_VERTEX_SHADER,V));glAttachShader(p,sh(GL_FRAGMENT_SHADER,F));glLinkProgram(p);int bad=0;
 set(p,0,1);bad+=px("linked, slots 0 and 1",p);GLuint q=copy(p);set(q,0,1);bad+=px("saved with 0/1, loaded, set to 0/1",q);
 set(p,30,31);q=copy(p);set(q,0,1);bad+=px("saved with 30/31, loaded, set to 0/1",q);set(q,5,1);set(q,0,1);bad+=px("same, slot changed to 5 and back to 0",q);
 printf("GL error %x, wrong: %d\n",glGetError(),bad);return bad;}
