"""Shared dependencies for fixtures compiling native DynaPoly_SetBgActor."""


def interaction_index(source):
    # Keep each engine's actual slot count, bucket calculation and collision policy.
    start = source.index("static DynaCollisionContext* sInteractionOwner;")
    end = source.index("void DynaPoly_SetInteractionContext(", start)
    return source[start:end]
