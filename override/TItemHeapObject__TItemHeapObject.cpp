// sonar-override: psov3 .text:0x80115728 portability
// TItemHeapObject's destructor, the first of its virtual functions and so the one whose unit holds its vtable. The
// decompilation defines it inline in this unit only, where CodeWarrior gave the console its one copy; the item units
// that destroy their own objects (TItemTimerEvent.cpp) call it with only its declaration. C++ needs an inline
// function's body in every unit that calls it, so on the host it is defined out of line here, which gives its vtable
// one home whatever the compiler inlines (Clang left both out).
TItemHeapObject::~TItemHeapObject() {}
