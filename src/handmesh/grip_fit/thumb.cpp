#include <fstream>
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <cmath>
namespace uevr{} using namespace uevr;
#define private public
#include "hand_mesh.hpp"
handmesh::HandMeshes m; float dx,dy,cx,cz,R=3.2f; // barrel radius (hand-mesh cm)
float dist(const handmesh::V3& p){ float vx=p.x-cx, vy=p.y, vz=p.z-cz; float a=vx*dx+vy*dy; float px=vx-a*dx, py=vy-a*dy; return std::sqrt(px*px+py*py+vz*vz); }
int main(int argc,char**argv){
  float th=atof(argv[1])*M_PI/180; cx=atof(argv[2]); cz=atof(argv[3]); int side=argc>4?atoi(argv[4]):1;
  dx=-std::sin(th); dy=std::cos(th)*(side?1:-1);
  std::ifstream f("../../../profile/VotV-Win64-Shipping/scripts/votv_hand_mesh.txt"); std::stringstream ss; ss<<f.rdbuf();
  m.load(ss.str()); auto& h=m.hands_[side]; h.hold=1; for(int i=0;i<5;++i) h.curl[i]=0;
  float ux=dy, uy=-dx; if(!side){ux=std::cos(th); uy=-std::sin(th)*-1; ux=dy*(1); }
  float best=-1e9, bb[5]={0};
  for(float a=-90;a<=90;a+=10) for(float b=-90;b<=90;b+=10) for(float t2=-30;t2<=60;t2+=15) for(float t3=-30;t3<=60;t3+=15){
    m.s.hold_thumb_swing[0]=a; m.s.hold_thumb_swing[1]=b; m.s.hold_deg[0][0]=0; m.s.hold_deg[0][1]=t2; m.s.hold_deg[0][2]=t3; m.skin(h);
    float md=1e9; int top[36]={0}, all[36]={0};
    for(size_t i=0;i<h.verts.size();++i){ auto& bn=h.bones[h.verts[i].b[0]]; if(bn.finger!=0) continue; auto p=h.out_p[i]; float d=dist(p); if(bn.seg<=1) d+=1.5f; md=std::min(md,d);
      if(bn.seg>=2 && d<R+0.7f){ float u=(p.x-cx)*ux+p.y*uy; float ang=std::atan2(p.z-cz,u)*180/M_PI; int k=((int)((ang+180)/10))%36; all[k]=1; if(std::fabs(ang)>120) top[k]=1; } }
    if(md<R) continue;
    int nt=0,na=0; for(int k=0;k<36;++k){nt+=top[k];na+=all[k];}
    float sc=nt*100+na*10-std::fabs(a)*0.1f-std::fabs(b)*0.1f;
    if(sc>best){best=sc; bb[0]=a;bb[1]=b;bb[2]=t2;bb[3]=t3;bb[4]=nt*1000+na;}
  }
  printf("thumb swing %.0f %.0f deg 0 %.0f %.0f  top/all %.0f\n",bb[0],bb[1],bb[2],bb[3],bb[4]);
  m.s.hold_thumb_swing[0]=bb[0]; m.s.hold_thumb_swing[1]=bb[1]; m.s.hold_deg[0][1]=bb[2]; m.s.hold_deg[0][2]=bb[3]; m.skin(h);
  std::ofstream o("thumb_out.txt"); for(size_t i=0;i<h.out_p.size();++i){auto p=h.out_p[i]; o<<p.x<<" "<<p.y<<" "<<p.z<<" "<<h.bones[h.verts[i].b[0]].finger<<"\n";}
}
