// head_pose.hpp: views 1/2 (UEVR 1.05 on UE4.27) give the eye midpoint and view yaw; view 0 alone gives nothing.
#include "head_pose.hpp"
#include <cstdio>
int main(){ headpose::HeadPose h; headpose::Pose p;
 UEVR_Vector3f l{-11,890,3208}, r{-11,896,3208}; UEVR_Rotatorf q{10,95,0};
 h.on_view(0,&l,&q,false); if(h.get(p)) return 1;
 h.on_view(1,&l,&q,false); h.on_view(2,&r,&q,false);
 if(!h.get(p)) return 2;
 std::printf("%.1f %.1f %.1f yaw %.1f ipd %.1f\n",p.x,p.y,p.z,p.yaw,p.ipd_cm);
 return (p.ipd_cm>5.9f&&p.ipd_cm<6.1f&&p.yaw==95)?0:3; }
