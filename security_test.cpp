#include "security.hpp"
#include <cstdio>
#include <cstdlib>
static int fails=0;
#define CHECK(c) do{ if(!(c)){ std::printf("FAIL: %s (line %d)\n",#c,__LINE__); ++fails; } }while(0)
int main(){
    using namespace sec;
    CHECK(toHex(sha256(std::string("abc")))=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(toHex(sha256(std::string("")))=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hmacHex("key","The quick brown fox jumps over the lazy dog")=="f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8");
    // подпись / replay / подмена / устаревший timestamp
    RequestVerifier v("secret");
    int64_t now=nowUnix();
    auto h=signRequest("secret","POST","/api/stats","{\"win\":1}","n1",now);
    CHECK(v.verify("POST","/api/stats","{\"win\":1}",h,now));
    CHECK(!v.verify("POST","/api/stats","{\"win\":1}",h,now));            // replay
    auto h2=signRequest("secret","POST","/api/stats","{\"win\":1}","n2",now);
    CHECK(!v.verify("POST","/api/stats","{\"win\":999}",h2,now));          // подмена тела
    auto h3=signRequest("secret","POST","/api/stats","x","n3",now-3600);
    CHECK(!v.verify("POST","/api/stats","x",h3,now));                       // старый timestamp
    // лимитеры
    TokenBucket tb(3,0.0001); CHECK(tb.tryConsume()&&tb.tryConsume()&&tb.tryConsume()); CHECK(!tb.tryConsume());
    SlidingWindowLimiter sw(2,60); CHECK(sw.allow("1.2.3.4")); CHECK(sw.allow("1.2.3.4")); CHECK(!sw.allow("1.2.3.4")); CHECK(sw.allow("5.6.7.8"));
    // PoW
    auto n=powSolve("challenge",3); CHECK(powValid("challenge",n,3));
    std::printf(fails? "TESTS FAILED\n":"all security tests passed\n");
    return fails;
}
