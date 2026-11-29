#include <fstream>
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <cmath>
namespace uevr{} using namespace uevr;
#define private public
#include "hand_mesh.hpp"
handmesh::HandMeshes m; float dx,dy,cx,cz;
float dist(const handmesh::V3& p){ float vx=p.x-cx, vy=p.y, vz=p.z-cz; float a=vx*dx+vy*dy; float px=vx-a*dx, py=vy-a*dy; return std::sqrt(px*px+py*py+vz*vz); }
float EMB=0; float mind(handmesh::Hand& h,int finger){ float md=1e9; for(size_t i=0;i<h.verts.size();++i){ auto& b=h.bones[h.verts[i].b[0]]; if(b.finger!=finger) continue; float d=dist(h.out_p[i]); if(b.seg<=1 && finger>0) d+=EMB; md=std::min(md,d); } return md; }
int cover(handmesh::Hand& h,int finger){ int bins[36]={0}; float ux=dy, uy=-dx; // u perpendicular to axis in XY
  for(size_t i=0;i<h.verts.size();++i){ if(h.bones[h.verts[i].b[0]].finger!=finger) continue; auto p=h.out_p[i]; float d=dist(p); if(d>3.65f+0.7f) continue;
    float a=std::atan2(p.z-cz,(p.x-cx)*ux+p.y*uy); int k=((int)((a+M_PI)/(2*M_PI)*36))%36; bins[k]=1; }
  int n=0; for(int k=0;k<36;++k) n+=bins[k]; return n; }
int main(int argc,char**argv){
  float R=atof(argv[1]), th=atof(argv[2])*M_PI/180; cx=atof(argv[3]); int side=1;
  dx=-std::sin(th); dy=std::cos(th);
  std::ifstream f("../../../profile/VotV-Win64-Shipping/scripts/votv_hand_mesh.txt"); std::stringstream ss; ss<<f.rdbuf();
  m.load(ss.str()); auto& h=m.hands_[side];
  for(int i=0;i<5;++i) h.curl[i]=0; m.skin(h);
  float lo=-15,hi=0; for(int it=0;it<40;++it){ cz=(lo+hi)/2; if(mind(h,-1)<R) hi=cz; else lo=cz; } cz=lo+(argc>4?atof(argv[4]):0); EMB=(argc>4?atof(argv[4]):0)+0.3f;
  printf("cz %.2f\n",cz);
  float best[5][3];
  for(int fg=0;fg<5;++fg){
    for(int i=0;i<5;++i) h.curl[i]=0; h.curl[fg]=1;
    float bs=-1e9; float ba[3]={0,0,0};
    float a1lo=fg?0:-60, a1hi=fg?100:40;
    for(float a1=a1lo;a1<=a1hi;a1+=5) for(float a2=(fg?0:-40);a2<=110;a2+=5) for(float a3=(fg?0:-40);a3<=90;a3+=10){
      if(fg){ if(a3>a2+10) continue; }
      float* d = fg? m.s.seg_deg : m.s.thumb_deg; d[0]=a1; d[1]=a2; d[2]=a3; m.skin(h);
      float md=mind(h,fg); if(md<R) continue;
      float score = fg ? cover(h,fg)*100 + (a1+a2+a3)*0.1f - 3*(md-R) : -(md-R)*10 - std::fabs(a1)*0.02f; // thumb: hug the barrel
      if(score>bs){bs=score; ba[0]=a1;ba[1]=a2;ba[2]=a3;}
    }
    for(int k=0;k<3;++k) best[fg][k]=ba[k];
    float* d = fg? m.s.seg_deg : m.s.thumb_deg; for(int k=0;k<3;++k) d[k]=ba[k]; m.skin(h);
    printf("finger %d deg %.0f %.0f %.0f  gap %.2f cov %d\n",fg,ba[0],ba[1],ba[2],mind(h,fg)-R,cover(h,fg));
  }
  // write combined pose: skin each finger separately and take its verts
  std::ofstream o("wrap_out.txt");
  std::vector<handmesh::V3> P(h.verts.size());
  for(int fg=-1;fg<5;++fg){
    for(int i=0;i<5;++i) h.curl[i]=0; if(fg>=0){ h.curl[fg]=1; float* d = fg? m.s.seg_deg : m.s.thumb_deg; for(int k=0;k<3;++k) d[k]=best[fg][k]; }
    m.skin(h); for(size_t i=0;i<h.verts.size();++i) if(h.bones[h.verts[i].b[0]].finger==fg) P[i]=h.out_p[i];
  }
  for(size_t i=0;i<P.size();++i) o<<P[i].x<<" "<<P[i].y<<" "<<P[i].z<<" "<<h.bones[h.verts[i].b[0]].finger<<"\n";
}
