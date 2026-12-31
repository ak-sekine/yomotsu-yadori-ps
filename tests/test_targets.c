#include "../src/game.h"
#include <stdio.h>
#include <math.h>
int main(){Game g;game_init(&g);int fail=0,ok=0;for(int c=0;c<CELL_COUNT;c++)if(cells[c].room){g.cell=c;g.region=cells[c].region;
 for(int t=0;t<4;t++){ObjectPose p;if(!game_target_pose(c,t,&p)){fail++;continue;}int found=0;
 for(int dz=-400;dz<=400&&!found;dz+=200)for(int dx=-400;dx<=400&&!found;dx+=200){g.x=cells[c].x*CELL_SIZE+dx;g.z=cells[c].z*CELL_SIZE+dz;int ax=p.x-g.x,az=p.z-g.z;if(!ax&&!az)continue;
 double y=p.y+p.height/2-EYE_HEIGHT,dist=sqrt((double)ax*ax+(double)az*az);int yaw=(int)round(atan2(ax,-az)*128/3.14159265358979),pt=(int)round(atan2(y,dist)*128/3.14159265358979);
 for(int a=-3;a<=3&&!found;a++)for(int b=-3;b<=3&&!found;b++){g.angle=(yaw+a+256)&255;g.pitch=pt+b;if(g.pitch>=-44&&g.pitch<=44&&game_focus(&g)==t)found=1;}
 }
 if(found)ok++;else{printf("unreachable %d %d %s %s\n",c,t,targets[cells[c].target+t].label,targets[cells[c].target+t].art);fail++;}}
 }printf("targets %d/%d\n",ok,ok+fail);return fail!=0;}
