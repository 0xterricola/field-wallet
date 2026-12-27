// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace field {
// A small session-only memo for read-only program evidence, never balances,
// holdings, definitions, fee quotes or approval authority. A caller checks the
// *same zone, wallet scope, height and block hash* before and after reading.
// If the head moves, discard all observations and redo any cache-dependent
// result through the ordinary uncached path. No cross-head inference.
class DisplayProgramEvidenceCache {
public:
    struct Anchor {
        std::string scope,zone,hash;
        uint64_t height=0;
        bool operator==(const Anchor&) const = default;
    };
    void begin(const std::optional<Anchor>& anchor) {
        if(!anchor||!anchor->height||anchor->hash.size()!=64||anchor->scope.empty()||anchor->zone.size()!=64||
           !anchor_||*anchor_!=*anchor) {
            values_.clear();
            anchor_.reset();
        }
        if(anchor&&anchor->height&&anchor->hash.size()==64&&!anchor->scope.empty()&&anchor->zone.size()==64)
            anchor_=anchor;
        reused_=false;
    }
    template<class Fetch>
    std::optional<std::string> read(const std::string& id,Fetch&& fetch) {
        if(anchor_) {
            const auto it=values_.find(id);
            if(it!=values_.end()){reused_=true;return it->second;}
        }
        auto value=fetch(id);
        if(anchor_&&value&&value->size()<=512*1024&&values_.size()<32)
            values_.emplace(id,*value);
        return value;
    }
    // A batch may also reuse a fresh public owner read within this one
    // operation. It must be discarded on the same end-anchor mismatch.
    void noteBatchReuse() { reused_=true; }
    // False means a cache-dependent response must not be published.
    bool finish(const std::optional<Anchor>& anchor) {
        const bool same=anchor_&&anchor&&*anchor_==*anchor;
        const bool usable=same||!reused_;
        if(!same){values_.clear();anchor_.reset();}
        reused_=false;
        return usable;
    }
private:
    std::optional<Anchor> anchor_;
    std::map<std::string,std::string> values_;
    bool reused_=false;
};
}
