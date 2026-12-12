// FIX (A): docs/fixes.md (FLinkedList::Del).
#include <cstdint>

#include "LinkUp/linkedlist.h"
#include "check.h"

TEST(linkup_del_on_an_empty_list) {
  FLinkedList<char> empty;
  char item = 0;
  empty.Del(&item);
  EXPECT(empty.head == nullptr && empty.tail == nullptr && empty.current == nullptr && empty.count == 0);
  FLinkedList<char> one;
  one.Add(&item);
  one.Del(&item);
  one.Del(&item);
  EXPECT(one.head == nullptr && one.tail == nullptr && one.count == 0);
}
