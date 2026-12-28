// SPDX-License-Identifier: GPL-3.0-or-later
#include "renderer/gl/gl.h"
#include "d3d9_gl.h"
#include "level00_meshes_many.h"
#ifdef _XBOX
#include <xtl.h>
#else
#include <stdio.h>
#endif
#include <stdint.h>
#include <string.h>
#include <math.h>

static void append_log(const char* msg){
#ifdef _XBOX
    OutputDebugStringA(msg); OutputDebugStringA("\n");
    HANDLE f=CreateFileA("game:\\d3d9_gl_levelmany.log",FILE_APPEND_DATA,FILE_SHARE_READ,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f!=INVALID_HANDLE_VALUE){ SetFilePointer(f,0,NULL,FILE_END); DWORD w=0; WriteFile(f,msg,(DWORD)strlen(msg),&w,NULL); WriteFile(f,"\r\n",2,&w,NULL); CloseHandle(f); }
#else
    printf("%s\n", msg);
#endif
}
static void draw(const float* verts,int vcount,const unsigned short* idx,int icount){
    using namespace openrac::gl;
    /* push into positive Z so D3D9 clip keeps it (shader passes Z through). */
    float tmp[10*256]; if(vcount>256) vcount=256;
    for(int i=0;i<vcount;i++){ const float* s=verts+i*10; float* d=tmp+i*10; d[0]=s[0]; d[1]=s[1]; d[2]=s[2]+0.8f; d[3]=s[3]; d[4]=s[4]; d[5]=s[5]; d[6]=s[6]; d[7]=s[7]; d[8]=s[8]; d[9]=s[9]; }
    GLuint vbo=0,ebo=0; glGenBuffers(1,&vbo); glGenBuffers(1,&ebo);
    glBindBuffer(GL_ARRAY_BUFFER,vbo); glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(vcount*10*sizeof(float)),tmp,GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(icount*sizeof(unsigned short)),idx,GL_STATIC_DRAW);
    const GLsizei stride=10*sizeof(float);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,stride,(const void*)(6*sizeof(float)));
    glUniform1f(glGetUniformLocation(0,"textured"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tcc"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tfx"),0.0f);
    glUniform1f(glGetUniformLocation(0,"tex_alpha_scale"),1.0f);
    glDrawElements(GL_TRIANGLES,icount,GL_UNSIGNED_SHORT,(const void*)0);
    glDeleteBuffers(1,&vbo); glDeleteBuffers(1,&ebo);
}
int main(){
    const int W=1280,H=720; openrac::d3d9_gl::set_screen(W,H);
    using namespace openrac::gl;
    glViewport(0,0,W,H);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glUniform2f(glGetUniformLocation(0,"pixel_offset"),0.0f,0.0f);
    glUniform1f(glGetUniformLocation(0,"fog_enable"),0.0f);
    glUniform3f(glGetUniformLocation(0,"fog_colour"),0.0f,0.0f,0.0f);
    glUniform1f(glGetUniformLocation(0,"alpha_test"),0.0f);
    glUniform1f(glGetUniformLocation(0,"alpha_ref"),0.0f);
    glUniform1f(glGetUniformLocation(0,"alpha_keep_failing"),0.0f);
    glUniform1i(glGetUniformLocation(0,"tex_T0"),0);
    glClearColor(0.10f,0.12f,0.20f,1.0f); glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    draw(lm0_v,LM0_VC,lm0_i,LM0_IC);
    draw(lm1_v,LM1_VC,lm1_i,LM1_IC);
    draw(lm2_v,LM2_VC,lm2_i,LM2_IC);
    draw(lm3_v,LM3_VC,lm3_i,LM3_IC);
    draw(lm4_v,LM4_VC,lm4_i,LM4_IC);
    draw(lm5_v,LM5_VC,lm5_i,LM5_IC);
    draw(lm6_v,LM6_VC,lm6_i,LM6_IC);
    draw(lm7_v,LM7_VC,lm7_i,LM7_IC);
    draw(lm8_v,LM8_VC,lm8_i,LM8_IC);
    draw(lm9_v,LM9_VC,lm9_i,LM9_IC);
    draw(lm10_v,LM10_VC,lm10_i,LM10_IC);
    draw(lm11_v,LM11_VC,lm11_i,LM11_IC);
    draw(lm12_v,LM12_VC,lm12_i,LM12_IC);
    glFinish();
    uint8_t px[4]={0,0,0,0}; int nonbg=0;
    int pts[5][2]={{W/2,H/2},{W/2-200,H/2},{W/2+200,H/2},{W/2,H/2-150},{W/2,H/2+150}};
    for(int i=0;i<5;i++){ glReadPixels(pts[i][0],pts[i][1],1,1,GL_RGBA,GL_UNSIGNED_BYTE,px); if(!(px[0]==26&&px[1]==31&&px[2]==51)) nonbg++; }
    uint8_t center[4]={0,0,0,0}; glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,center);
    char msg[160]; sprintf(msg,"d3d9_gl_levelmany: center rgba=(%u,%u,%u,%u) nonbg=%d/5",(unsigned)center[0],(unsigned)center[1],(unsigned)center[2],(unsigned)center[3],nonbg);
    append_log(msg);
    append_log(nonbg>0?"d3d9_gl_levelmany: PASS":"d3d9_gl_levelmany: FAIL");
    append_log("d3d9_gl_levelmany: done");
    openrac::d3d9_gl::present();
#ifdef _XBOX
    for(int i=0;i<300;i++){ Sleep(16); }
#endif
    return nonbg>0?0:1;
}
