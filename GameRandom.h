#pragma once
#include "SaveUtil.h"
// 引入异常体系（RNG 全量词表读档失败抛 SaveFormatError）
#include <array>
#include <cstdint>
#include <istream>
#include <ostream>

// MT19937 with the 624-word + cursor layout used by the released Windows saves.
// Explicit sampling avoids implementation-defined distribution and stream layouts.
class GameRandom {
    std::array<std::uint32_t,624> words_{};
    unsigned cursor_ = 624;

    std::uint32_t next(){
        if(cursor_ == words_.size()){
            for(unsigned i=0;i<words_.size();++i){
                const auto joined = (words_[i]&0x80000000u) |
                                    (words_[(i+1)%624]&0x7fffffffu);
                words_[i] = words_[(i+397)%624] ^ (joined>>1) ^
                            ((joined&1u) ? 0x9908b0dfu : 0u);
            }
            cursor_=0;
        }
        auto y=words_[cursor_++];
        y ^= y>>11;
        y ^= (y<<7)&0x9d2c5680u;
        y ^= (y<<15)&0xefc60000u;
        return y^(y>>18);
    }
public:
    explicit GameRandom(std::uint32_t value){seed(value);}
    void seed(std::uint32_t value){
        words_[0]=value;
        for(unsigned i=1;i<words_.size();++i)
            words_[i]=1812433253u*(words_[i-1]^(words_[i-1]>>30))+i;
        cursor_=624;
    }
    // 泛型区间采样：默认 float 路径与旧版逐位一致（存档 parity 不变）；
    // 显式 uniform<double> 复用同一 32 位采样流，仅提升中间精度。
    template<typename T = float>
    T uniform(T low,T high){
        T fraction;
        do {fraction=static_cast<T>(next())*static_cast<T>(0x1p-32);} while(fraction>=T(1));
        return low+(high-low)*fraction;
    }
    bool chance(double probability){
        double fraction;
        do {
            const auto low=next();
            const auto high=next();
            fraction=double((std::uint64_t(high)<<32)|low)*0x1p-64;
        } while(fraction>=1.);
        return fraction<probability;
    }
    int room(int count){
        const auto range=static_cast<std::uint32_t>(count);
        std::uint64_t product;
        do {product=std::uint64_t(next())*range;}
        while(static_cast<std::uint32_t>(product)<(0u-range)%range);
        return 1+int(product>>32);
    }
    friend std::ostream& operator<<(std::ostream& out,const GameRandom& r){
        for(auto word:r.words_)out<<word<<' ';
        return out<<r.cursor_;
    }
    friend std::istream& operator>>(std::istream& in,GameRandom& r){
        // 全量词表 + 游标：任一缺失/越界抛 SaveFormatError（内部异常契约）。
        // std::array 无流提取运算符，逐字经模板读取；游标单独读并校验。
        for(auto& word:r.words_)saveutil::readFields(in,word);
        saveutil::readFields(in,r.cursor_);
        if(r.cursor_>624)throw SaveFormatError("随机源游标越界");
        return in;
    }
};
