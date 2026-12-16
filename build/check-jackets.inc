void TestJackets() {
    struct Loader {
        int refs[32]{}, acquisitions=0, polls=0;
        unsigned request(int pv){assert(pv>=0 && pv<32 && !refs[pv]);++refs[pv];++acquisitions;return unsigned(pv);}
        void release(unsigned pv){assert(pv<32 && refs[pv]);--refs[pv];}
        bool poll(unsigned pv){assert(refs[pv]);++polls;return polls<=9;}
    } mock;
    std::array<std::array<Byte,80>,32> songs{};
    const Byte* ptrs[32]{};
    const int* rows[32]{};
    int ids[32]{};
    for(int i=0;i<32;++i){
        ids[i]=i; rows[i]=&ids[i]; ptrs[i]=songs[i].data();
        Write(songs[i].data(),0,&rows[i]);
    }
    List list{ptrs,32,0,0,0};
    JacketWindow w;
    w.update(list,0,mock);
    assert(mock.acquisitions==9 && mock.polls==9 && mock.refs[0] && mock.refs[31] && mock.refs[4]);
    w.update(list,16,mock);
    assert(mock.polls==18 && mock.acquisitions==9);
    assert(w.display(0,{100,512,512},16).id==100);
    list.selected=1;
    w.update(list,32,mock);
    assert(mock.acquisitions==10 && mock.refs[1] && !mock.refs[28]);
    assert(w.display(1,{101,512,512},32).id==101);
    list.selected=20;
    w.update(list,48,mock);
    assert(mock.refs[1] && mock.refs[20] && w.display(20,{},48).id==101);
    assert(w.display(20,{120,512,512},64).id==120);
    w.update(list,80,mock);
    assert(!mock.refs[1]);
    list.selected=3;
    w.update(list,96,mock);
    w.update(list,350,mock);
    assert(!mock.refs[20] && !w.display(3,{},350).width);
    list.count=2;list.selected=0;
    songs[0][0x41]=1;
    w.update(list,400,mock);
    assert(!mock.refs[0] && mock.refs[1] && !w.display(-1,{},400).width);
    w.update({},500,mock);
    for(int count:mock.refs) assert(!count);
    puts("PASS: immediate requests, neighbor prefetch, wrap, jump, timeout, random, release");
}
