#include <types.h>

#ifndef _ASID_H
#define _ASID_H

struct as;

void asid_init(int amount);

/** asid_get returns a unique asid, potentially stealing from another AS
 *
 * @param requester The AS requesting the ASID
 * @returns -1 when no asid is available
 */
int asid_get(struct as* requester);

/** asid_reclaim returns back the given asid to
 * the pool of available ids
 */
void asid_reclaim(int asid);

/** asid_ensure_valid checks if an AS has a valid ASID, if not allocate one
 *
 * @param as The address space to validate
 * @param needs_shootdown Output: true if TLB shootdown needed
 * @returns EOK on success, error code otherwise
 */
int asid_ensure_valid(struct as* as, bool* needs_shootdown);

#endif