// prints item lists for all steps: fast (scan_all) or slow (scan)
#include "audit.h"
#include "report.h"
#include <cstdio>
#include <cstring>
#include <iostream>
int main(int c,char**v){ rsu::set_env("GIT_ATTR_NOSYSTEM","1"); rsu::set_env("GIT_INDEX_FILE","/no"); rsu::set_env("GIT_DIFF_OPTS","");
 rsu::Git g(v[1]); auto h=g.commit(c>3?v[3]:"HEAD"); auto s=g.steps(c>4?g.commit(v[4]):"",h); size_t N=c>5?atoi(v[5]):s.size(); if(s.size()>N) s.resize(N);
 auto p=[&](size_t i,const rsu::Report&r){std::cout<<i<<" "<<s[i].after<<" "<<rsu::json_report(r)<<"\n";};
 if(!strcmp(v[2],"fast")) rsu::scan_all(g,s,[&](size_t i,const std::vector<rsu::Change>&,rsu::Report&r){p(i,r);}); else for(size_t i=0;i<s.size();++i) p(i,rsu::scan(g,s[i].before,s[i].after)); }
