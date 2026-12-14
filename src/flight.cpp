#include "flight.hpp"
#include "team.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace grand::detail {

Flight::Flight(int inputs,int outputs,int sampleRate,int lag)
    : count(inputs),channels(outputs),delay(lag) {
    // At most 1.5 ms, below the earliest geometrical arrival.
    while (2*hop<=sampleRate*.0015) hop*=2;
    const int n=2*hop;
    stride=hop+8; // positive frequencies including DC and Nyquist, padded
    parts=(delay-1)/hop;
    if (count<=0 || outputs<1 || outputs>4 || parts<1)
        throw std::invalid_argument("Invalid propagation geometry");
    for (auto& [re,im]:buffers) {
        re.resize(n);
        im.resize(n);
    }
    order.resize(n);
    cosine.resize(hop);
    sine.resize(hop);
    for (int i=1;i<n;++i) order[i]=order[i/2]/2+(i%2)*hop;
    for (int k=0;k<hop;++k) {
        const double a=std::numbers::pi*k/hop;
        cosine[k]=std::cos(a);
        sine[k]=std::sin(a);
    }
    arrival.fill(delay);
    input.resize(count*hop);
    history.resize(parts*count*2*stride);
    kernel.resize(channels*history.size());
    pending.resize(channels*delay);
    output.resize(channels*hop);
    carry.resize(channels*hop);
}

void Flight::transform(Scratch& scratch,bool inverse) noexcept {
    auto& [re,im]=scratch;
    const int n=2*hop;
    for (int i=0;i<n;++i) if (order[i]>i) {
        std::swap(re[i],re[order[i]]);
        std::swap(im[i],im[order[i]]);
    }
    for (int width=1;width<n;width*=2) {
        const int interval=hop/width;
        for (int i=0;i<n;i+=2*width) for (int j=0;j<width;++j) {
            const int a=i+j,b=a+width;
            const double c=cosine[j*interval];
            const double s=inverse ? sine[j*interval] : -sine[j*interval];
            const double x=c*re[b]-s*im[b],y=c*im[b]+s*re[b];
            re[b]=re[a]-x;
            im[b]=im[a]-y;
            re[a]+=x;
            im[a]+=y;
        }
    }
}

void Flight::forward(Scratch& scratch,const double* samples,double* bins) noexcept {
    auto& [re,im]=scratch;
    std::copy_n(samples,hop,re.begin());
    std::fill(re.begin()+hop,re.end(),0.);
    std::fill(im.begin(),im.end(),0.);
    transform(scratch,false);
    std::copy_n(re.begin(),hop+1,bins);
    std::copy_n(im.begin(),hop+1,bins+stride);
}

void Flight::setKernel(int receiver,int source,const float* samples) {
    for (int j=0;j<hop;++j)
        if (samples[j]!=0) throw std::invalid_argument("Acoustic path shorter than hop");
    int first=hop;
    while (first<delay && samples[first]==0) ++first;
    arrival[receiver]=std::min(arrival[receiver],first);
    for (int p=0;p<parts;++p) {
        const int start=(p+1)*hop;
        for (int i=0;i<hop;++i) input[i]=start+i<delay ? samples[start+i] : 0.;
        auto* dst=kernel.data()+((receiver*parts+p)*count+source)*2*stride;
        forward(buffers[0],input.data(),dst);
    }
    std::fill_n(input.begin(),hop,0.);
}

void Flight::advance(Team* team) noexcept {
    const int bank=count*2*stride;
    const int threads=team ? team->size() : 1;
    auto encode=[&](int worker) {
        const int end=count*(worker+1)/threads;
        for (int k=count*worker/threads;k<end;++k)
            forward(buffers[worker],input.data()+k*hop,history.data()+write*bank+k*2*stride);
    };
    if (team) team->compute(encode); else encode(0);

    // Partition p begins at delay (p+1)*hop, so at this boundary the
    // newest input can contribute to the next output block. The second
    // half of every linear convolution overlaps the following block.
    auto decode=[&](int worker) {
        auto& re=buffers[worker].re;
        auto& im=buffers[worker].im;
        for (int o=worker;o<channels;o+=threads) {
            std::fill(re.begin(),re.end(),0.);
            std::fill(im.begin(),im.end(),0.);
            for (int p=0;p<parts;++p) {
                int read=write-p;
                if (read<0) read+=parts;
                const double* x=history.data()+read*bank;
                const double* h=kernel.data()+(o*parts+p)*bank;
                for (int k=0;k<count;++k,x+=2*stride,h+=2*stride) {
#if defined(__GNUC__) || defined(__clang__)
                    #pragma omp simd
#endif
                    for (int i=0;i<=hop;++i) {
                        re[i]+=x[i]*h[i]-x[stride+i]*h[stride+i];
                        im[i]+=x[i]*h[stride+i]+x[stride+i]*h[i];
                    }
                }
            }
            for (int i=1;i<hop;++i) {
                re[2*hop-i]=re[i];
                im[2*hop-i]=-im[i];
            }
            transform(buffers[worker],true);
            const double scale=.5/hop;
            for (int i=0;i<hop;++i) {
                output[o*hop+i]=carry[o*hop+i]+scale*re[i];
                carry[o*hop+i]=scale*re[hop+i];
            }
        }
    };
    if (team) team->compute(decode); else decode(0);
    if (++write==parts) write=0;
}

Flight::Signals Flight::step(const float* forces,const Signals& tails,Team* team) noexcept {
    Signals difference{};
    for (int k=0;k<count;++k) input[k*hop+cursor]=forces[k];
    // Transform roundoff cannot precede the shortest physical path.
    if (elapsed<delay && (elapsed || std::any_of(forces,forces+count,[](float j){return j!=0;})
            || std::any_of(tails.begin(),tails.end(),[](float t){return t!=0;}))) ++elapsed;
    for (int o=0;o<channels;++o) {
        auto& delayed=pending[o*delay+next];
        const double current=elapsed<=arrival[o] ? delayed : output[o*hop+cursor]+delayed;
        delayed=tails[o];
        difference[o]=float(current-previous[o]);
        previous[o]=current;
    }
    if (++next==delay) next=0;
    if (++cursor==hop) {
        advance(team);
        cursor=0;
    }
    return difference;
}

void Flight::reset() noexcept {
    previous={};
    cursor=write=next=elapsed=0;
    std::fill(input.begin(),input.end(),0.);
    std::fill(output.begin(),output.end(),0.);
    std::fill(carry.begin(),carry.end(),0.);
    std::fill(history.begin(),history.end(),0.);
    std::fill(pending.begin(),pending.end(),0.f);
}

} // namespace grand::detail
