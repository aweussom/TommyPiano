#include "common/engine.hpp"
#include <cstdio>

int main(){
    double value=-1;
    for(auto text:{"0.75","0,75"," +0.75 ","7.5e-1"}){
        if(!rg::parse(rg::Level,text,value)||value!=.75){
            std::fprintf(stderr,"Incorrect decimal value for '%s': %g\n",text,value);
            return 1;
        }
    }
    for(auto text:{"0.5junk","0.7.5","0,7.5","1e","nan","inf","", " "}){
        value=-1;
        if(rg::parse(rg::Level,text,value)||value!=-1){
            std::fprintf(stderr,"Invalid parameter accepted: '%s'\n",text);
            return 1;
        }
    }
    return rg::parse(rg::Language,"EN",value)&&value==1 ? 0 : 1;
}
