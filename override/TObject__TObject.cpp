// sonar-override: psov3 .text:0x8022AA70 interpolation
// An object's end, told to the seam that names the objects' draws (seam/objects.cpp, preburst_object_gone): an
// object the game makes later at the same address is another, whose draws never blend with this one's. Every object
// ends here, whatever its class and whichever heap it lies in, as each class's destructor ends in its base's.
// Everything else is the game's. Nothing in the decompilation retires it: the presenter's identity is not the
// console's.
#include "preburst_seam.h"

TObject::~TObject() {
    preburst_object_gone(this);
    if (!(m_flags & DISALLOW_DESTRUCTION)) {
        m_flags |= DISALLOW_DESTRUCTION;
        _delete_children();
        remove_parent();
    }
}
