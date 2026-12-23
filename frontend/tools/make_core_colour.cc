// Makes the table inside core_colour.dat. Compile it with libmistral of https://github.com/Ravenslofty/mistral;
// the file on the card is "FETZ", the size of the table (32 bits) and the table compressed with zlib.
// Makes the table with which the program finds the colour of the OSD in the file of any core
#define private public
#define protected public
#include "cyclonev.h"
#include <stdio.h>
#include <string.h>
#include <map>
#include <string>
#include <algorithm>
#include <array>
using namespace mistral; typedef CycloneV C; typedef std::vector<uint32_t> V;
static C*m; static int bad=0;
static uint32_t rel(C::rnode_coords s,int x,int y){int dx=(int)s.x()-x+128,dy=(int)s.y()-y+128;if(dx<0||dx>255||dy<0||dy>255||s.t()>62){bad++;return ~0u;}return 0;}
static uint32_t pack(C::rnode_coords s,int x,int y,std::map<uint32_t,int>&dxy){rel(s,x,y);uint32_t k=((int)s.x()-x+128)<<8|((int)s.y()-y+128);int i=dxy.emplace(k,(int)dxy.size()).first->second;return s.t()<<26|i<<10|s.z();}
int main(int,char**a){m=C::get_model("5CSEBA6U23I7");auto&di=m->di;std::map<uint32_t,int> dxy;
 V out;auto sec=[&](const V&v){out.push_back(v.size());out.insert(out.end(),v.begin(),v.end());};out.push_back(0x314E5446);
 out.push_back(di.cram_sx);out.push_back(di.cram_sy);out.push_back(di.frame_size);out.push_back(di.tile_sx);out.push_back(di.tile_sy);
 uint32_t mp=m->max_pram_block_size();out.push_back((di.frame_size+2)*4+104+(di.frame_size+2)*4*((mp+di.frame_size-1)/di.frame_size)); // where the frames begin
 {V v;for(auto z:di.noedcrc_zones)v.push_back(z);sec(v);} {V v;for(uint32_t x=0;x<di.tile_sx;x++)v.push_back(di.x_to_bx[x]);sec(v);}
 auto kind=[&](int x,int y){auto t=m->tile_types[C::xycoords(x,y).v];return t==C::T_LAB?1:t==C::T_MLAB?2:t==C::T_M10K?3:0;};
 {V v;for(uint32_t y=0;y<di.tile_sy;y++)for(uint32_t x=0;x<di.tile_sx;x++)v.push_back(kind(x,y));sec(v);}
 static const C::bmux_type_t it[]={C::LUT_MASK,C::TMODE,C::BMODE,C::TDFF0,C::TDFF1,C::TDFF1L,C::BDFF0,C::BDFF1,C::BDFF1L,C::TPKREG0,C::TPKREG1,C::BPKREG0,C::BPKREG1,C::TEF_SEL,C::BEF_SEL,C::T_FEEDBACK_SEL,C::B_FEEDBACK_SEL,C::TSLOAD_EN,C::BSLOAD_EN};
 for(int ml=0;ml<2;ml++){V v;for(int c=0;c<10;c++)for(auto t:it){auto b=m->bmux_find(ml?C::bm_mlab:C::bm_lab,t);auto*bt=C::bmux_cram_bpos+2*(b->bit_offset+c*b->bits);for(int i=0;i<b->bits;i++,bt+=2)v.push_back(bt[0]|bt[1]<<16);}printf("cell bits %zu\n",v.size()/10);sec(v);}
 // ports: node relative to the tile
 static const C::port_type_t in[]={C::A,C::B,C::C,C::D,C::E0,C::E1,C::F0,C::F1},ou[]={C::FFT0,C::FFT1,C::FFT1L,C::FFB0,C::FFB1,C::FFB1L};
 auto ports=[&](bool lab,bool o){V v;std::vector<uint64_t> n;for(int k=0;k<(lab?(o?60:80):40);k++){std::map<uint32_t,int> cnt;for(uint32_t y=0;y<di.tile_sy;y++)for(uint32_t x=0;x<di.tile_sx;x++){int q=kind(x,y);if(lab?q!=1&&q!=2:q!=3)continue;C::pnode_coords p=lab?C::pnode_coords(q==2?C::MLAB:C::LAB,C::xycoords(x,y),o?ou[k%6]:in[k%8],k/(o?6:8),-1):C::pnode_coords(C::M10K,C::xycoords(x,y),o?(k<20?C::DATAAOUT:C::DATABOUT):(k<20?C::DATAAIN:C::DATABIN),-1,k%20);auto r=m->pnode_to_rnode(p);if(r==0xffffffff){cnt[~0u]++;continue;}cnt[pack(m->ri2rc(r),x,y,dxy)]++;}
  auto b=std::max_element(cnt.begin(),cnt.end(),[](auto&a,auto&b){return a.second<b.second;});if(cnt.size()!=1)printf("port %d%d %d: %zu forms, best %d\n",lab,o,k,cnt.size(),b->second);v.push_back(b->first);}sec(v);};
 // nodes
 struct T{std::string k;};std::map<std::vector<uint32_t>,int> nt;std::map<std::vector<uint32_t>,int> tt;std::map<uint32_t,std::vector<std::pair<int,uint32_t>>> tiles;
 std::map<int,int> slots;for(uint32_t i=0;i<m->rnode_index_count();i++){auto r=m->ri2ro(i);if(!r||r->pattern()==0xff)continue;int p=r->pattern();if(p!=0xfe&&!slots.count(p)){auto&q=C::rmux_patterns[p];int mx=-1;for(int h=0;h<q.hashdiv;h++)mx=std::max<int>(mx,C::rmux_vhash[q.o_vhash+h]);slots[p]=mx+1;}
  auto d=r->rc();std::vector<uint32_t> k{(uint32_t)p,p==0xfe?0u:(uint32_t)(r->fw_pos()-m->pos2bit(d.p()))};if(p==0xfe)k.push_back(pack(m->ri2rc(r->sources_begin()[0]),d.x(),d.y(),dxy));else{auto*bm=r->sources_backward_mapping(m->rsrc_info);for(int s=0;s<slots[p];s++)k.push_back(bm[s]==0xff?~0u:pack(m->ri2rc(r->sources_begin()[bm[s]]),d.x(),d.y(),dxy));}
  int id=nt.emplace(k,(int)nt.size()).first->second;tiles[d.t()<<14|d.y()*di.tile_sx+d.x()].push_back({(int)d.z(),(uint32_t)id});}
 V pins;FILE*f=fopen(a[1],"r");char b[200],pn[50];while(fscanf(f,"%199s %49s",b,pn)==2){char t[20],port[40];int x,y,i=-1,pi;if(sscanf(b,"%19[A-Z].%d.%d.%d:%39[A-Z0-9].%d",t,&x,&y,&i,port,&pi)!=6){i=-1;if(sscanf(b,"%19[A-Z].%d.%d:%39[A-Z0-9].%d",t,&x,&y,port,&pi)!=5)return printf("pin %s\n",b),1;}
  C::pnode_coords p(m->block_type_lookup(t),C::xycoords(x,y),m->port_type_lookup(port),i,pi);auto r=m->pnode_to_rnode(p);if(r==0xffffffff)r=m->pnode_to_rnode(C::pnode_coords(m->block_type_lookup(t),C::xycoords(x,y),m->port_type_lookup(port),i,-1));if(r==0xffffffff)printf("no node for %s\n",b);auto c=m->ri2rc(r);pins.push_back(c.t()<<26|c.x()<<17|c.y()<<10|c.z());}sec(pins);
 ports(true,false);ports(true,true);ports(false,false);ports(false,true);
 V pat(256,0),pd;for(auto&s:slots){auto&q=C::rmux_patterns[s.first];pat[s.first]=pd.size();pd.push_back(q.bits);pd.push_back(s.second);for(int i=0;i<q.bits;i++)pd.push_back(C::rmux_xy[q.o_xy*2+2*i]|C::rmux_xy[q.o_xy*2+2*i+1]<<16);for(int i=0;i<s.second;i++)pd.push_back(C::rmux_vals[q.o_vals+i]);}sec(pat);sec(pd);
 V no(nt.size()),nd;for(auto&n:nt){no[n.second]=nd.size();nd.push_back(n.first[0]);nd.insert(nd.end(),n.first.begin()+1,n.first.end());}sec(no);sec(nd);
 V idx(64*di.tile_sx*di.tile_sy,~0u);for(auto&t:tiles){auto v=t.second;std::sort(v.begin(),v.end());std::vector<uint32_t> k;for(auto&e:v){if(e.second>>22)bad++;k.push_back(e.first<<22|e.second);}int id=tt.emplace(k,(int)tt.size()).first->second;idx[(t.first>>14)*di.tile_sx*di.tile_sy+(t.first&16383)]=id;}
 V to(tt.size()+1),td;{std::vector<const std::vector<uint32_t>*> o(tt.size());for(auto&t:tt)o[t.second]=&t.first;for(size_t i=0;i<o.size();i++){to[i]=td.size();td.insert(td.end(),o[i]->begin(),o[i]->end());}to[o.size()]=td.size();}sec(idx);sec(to);sec(td);
 
 printf("node forms %zu (%zu words) tile forms %zu (%zu words) steps %zu bad %d\n",nt.size(),nd.size(),tt.size(),td.size(),dxy.size(),bad);{V v;for(int ml=0;ml<2;ml++)for(auto ty:{C::SLOAD_SEL,C::SLOAD_INV,C::SLOAD_EN}){auto b=m->bmux_find(ml?C::bm_mlab:C::bm_lab,ty);auto*bt=C::bmux_cram_bpos+2*b->bit_offset;v.push_back(bt[0]|bt[1]<<16);}sec(v);
 V u;for(int k=1;k<3;k++){std::map<uint32_t,int> c;for(uint32_t y=0;y<di.tile_sy;y++)for(uint32_t x=0;x<di.tile_sx;x++){int q=kind(x,y);if(q!=1&&q!=2)continue;auto n=m->pnode_to_rnode(C::pnode_coords(q==2?C::MLAB:C::LAB,C::xycoords(x,y),C::DATAIN,-1,k));if(n==0xffffffff){printf("no DATAIN\n");continue;}c[pack(m->ri2rc(n),x,y,dxy)]++;}printf("DATAIN.%d %zu forms\n",k,c.size());u.push_back(c.begin()->first);}sec(u);V dv(dxy.size());for(auto&d:dxy)dv[d.second]=d.first;sec(dv);
 // how far from a wire of one kind those of another kind take it
 V re(64*64,0x00ff00ff);std::vector<uint32_t> dl(dxy.size());for(auto&d:dxy)dl[d.second]=d.first;std::vector<const std::vector<uint32_t>*> nk(nt.size());for(auto&q:nt)nk[q.second]=&q.first;std::vector<std::vector<bool>> seen(64,std::vector<bool>(nt.size()));for(auto&ti:tiles)for(auto&e:ti.second)seen[ti.first>>14][e.second]=true;
 for(int dt=0;dt<64;dt++)for(size_t q=0;q<nk.size();q++)if(seen[dt][q])for(size_t i=2;i<nk[q]->size();i++){uint32_t s=(*nk[q])[i];if(s==~0u)continue;uint32_t p=dl[(s>>10)&0xffff];int dx=256-(int)(p>>8),dy=256-(int)(p&255);if(dx<0||dx>255||dy<0||dy>255)return puts("reach"),1;uint32_t&w=re[(s>>26)*64+dt];int a=w>>24,b=w>>16&255,c=w>>8&255,d=w&255;if(w==0x00ff00ffu){a=b=dx;c=d=dy;}else{a=std::min(a,dx);b=std::max(b,dx);c=std::min(c,dy);d=std::max(d,dy);}w=a<<24|b<<16|c<<8|d;}
 {double all=0;int k=0;for(auto w:re)if(w!=0x00ff00ffu){k++;all+=((w>>16&255)-(w>>24)+1)*((w&255)-(w>>8&255)+1);}printf("reach: %d pairs, %.1f tiles on average\n",k,all/k);}sec(re);size_t w=0;(void)w;}
 f=fopen(a[2],"wb");fwrite(out.data(),4,out.size(),f);fclose(f);printf("%zu bytes\n",out.size()*4);}
