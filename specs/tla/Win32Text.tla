-------------------------- MODULE Win32Text --------------------------
EXTENDS Integers
(*
 * One window. Sample WM_CHAR units at control and surrogate boundaries
 * plus the pair for U+1F600. Focus changes and close requests interrupt
 * the stream. Physical keys do not participate. Zero denotes no pending
 * high or no emitted scalar. UTF-8 encoding and queueing are abstracted.
 *)
High == {55296, 55357, 56319}
Low == {56320, 56832, 57343}
Controls == {0, 8, 9, 13, 31, 127, 128, 159}
Bmp == {32, 126, 160, 55295, 57344, 65535}
Units == High \cup Low \cup Controls \cup Bmp
Boundaries == {-1, -2, -3}  \* WM_SETFOCUS, WM_KILLFOCUS, WM_CLOSE

VARIABLES pending, emitted, previous, current

Init ==
    /\ pending = 0 /\ emitted = 0
    /\ previous = -1 /\ current = -1

Next ==
    /\ previous' = current
    /\ current' \in Units \cup Boundaries
    /\ LET u == current' IN
       /\ pending' = IF u \in 55296..56319 THEN u ELSE 0
       /\ emitted' =
           CASE u < 32 \/ u \in 127..159 \/ u \in 55296..56319 -> 0
             [] u \in 56320..57343 ->
                  IF pending = 0 THEN 0
                  ELSE 65536 + (pending - 55296) * 1024 + (u - 56320)
             [] OTHER -> u

\* Compare with the last two messages independently of the decoder.
PendingValid == pending = IF current \in High THEN current ELSE 0

Delivery ==
    IF previous \in High /\ current \in Low
    THEN /\ emitted \in 65536..1114111
         /\ (emitted - 65536) \div 1024 = previous - 55296
         /\ (emitted - 65536) % 1024 = current - 56320
    ELSE emitted = IF current \in Bmp THEN current ELSE 0
======================================================================
