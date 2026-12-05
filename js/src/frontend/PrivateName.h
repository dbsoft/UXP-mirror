/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*-
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef frontend_PrivateName_h
#define frontend_PrivateName_h

#include "jsatom.h"
#include "vm/String.h"

namespace js {

// A private name declared by a class body. `atom` is the name as written
// (`#x`, diagnostics only); `key` is a per-declaration unique atom used as the
// actual property key so unrelated classes do not collide and a derived class
// cannot shadow a base class's private method. `key` keeps the leading '#' so
// NameNode::isPrivateName() continues to work unchanged.
struct PrivateName
{
    JSAtom* atom;       // Source atom, e.g. "#c". Used for lookups.
    PropertyName* key;  // Unique mangled key, e.g. "#c~0". Used as the property key.
    uint32_t pos;       // Offset of the first use or declaration.
    bool declared;      // False while the name is only provisionally declared.

    PrivateName() : atom(nullptr), key(nullptr), pos(0), declared(false) {}
    PrivateName(JSAtom* atom, PropertyName* key) : atom(atom), key(key) {}

    bool isNull() const { return key == nullptr; }
};

} // namespace js

#endif /* frontend_PrivateName_h */