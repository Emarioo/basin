This document describes problems in languages and how
we solve them in Basin. Some are mild, some are problems just for
me, some solutions are probably bad but where I would like to experiment.

Inspiration from many different languages.

# C requiring declaration and definition

In C if you want files to refer to functions in each other file then you must solve it
by creating a header with declaration for the functions. Then in the respective file
you must include it and then write your implementation in there.

I have gotten used to it and don't particularly mind it anymore but it's still annoying
to add another parameter to the implementation and then you have to add it to the declaration as well.

My solution to this problem is circular imports.

Another solution would be folder-based packages where a file in a folder can access functions
from other files in that same folder without imports. (Odin does this)

A problem with circular imports is the confusing spider net it can create. Everyone depends on everyone.
We will see if this becomes a problem or not.

# Public API declarations

This is a follow-up from the previous "C requiring declaration and definition".

In C you have headers that declare functions. Headers are often minimal and you see exactly
which parameters, return type, and description of special behaviour to look out for when
using the function. Great, nothing to add there.

With the previous problem we introduced circular imports where we only need function definitions.
The question becomes: "How do we provide the API to Basin libraries?"

We have two scenarios to consider. In the first case we just copy the library's source code into our project
and import it like any other file. In the second case we download a static library along with function bindings for
relevant languages.

At the very least Basin libraries should expose C and Basin bindings.

Our options to create the bindings are as follows:
- Auto-generated. When compiling library it will look for functions annotated with `@export` and 
dump their declaration in a `baudio-bind.bsn` and `baudio.h` (baudio is the library name).
- Write bindings by hand.

The issue with auto-generated is that they don't provide good comments. You may want to add extra comments
at the top for some general information. The generator could look for `@BINDING_DESCRIPTION` and `@FUNCBIND_DESC` which
is attached to the top and per function respectively. We are getting into meta-programming territory which probably won't
cover our use cases in practise. In the C header case we may use some Basin built in types like strings
arrays, bucket arrays as parameters. When writing C code the functions to iterate the bucket array are note available because
they exist in Basin standard library. Of course this happens if you make a bad library API. You shouldn't expose Basin specific types
in the first place.

Auto-generated is not all bad. If we hand-wrote the bindings then we have three places to keep up to date. Basin bindings, C headers, and implementation in Basin.
Very annoying and easy to get inconsistent parameters (which can cause segfault) unless we get compiler warnings when they mismatch.

An important thing: To allow hand-written bindings in a good way we should allow declarations and definitions like C does. However, declarations are optional.
If declaration exists then it must match the signature of the definition. This ensures the bindings file won't get outdated. Doing this for C header is harder.
This is where auto generating C headers is a good idea.

Final solution for library API?
```
releases
    baudio-0.1.0-linux-x86_64
        include
            baudio.h         (auto-generated when compiling baudio.bsn)
        import
            baudio-bind.bsn  (copied from src)
        lib
            libbaudio.a
src
    baudio-bind.bsn   (hand-written bindings)
    baudio.bsn        (implementation, imports baudio-bind.bsn to throw compiler error when bindings
                       and definitions are inconsistent)
```

In some cases you may have a huge library with many functions. In that case generating basin and C bindings might be best.
Vulkan has tons for example. However they probably use some specialized meta-programming C header generation tool.


