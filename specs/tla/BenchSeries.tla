--------------------------- MODULE BenchSeries ---------------------------
EXTENDS Naturals, Sequences

CONSTANT Limit
VARIABLES retained, accepted, rejected, latestOK
vars == <<retained, accepted, rejected, latestOK>>

Init == /\ retained = <<>>
        /\ accepted = 0
        /\ rejected = 0
        /\ latestOK = FALSE

Record(hash, valid) ==
  LET ok == valid /\ (retained = <<>> \/ Head(retained).hash = hash)
      row == [hash |-> hash, first |-> accepted % 2, index |-> accepted + 1]
      buffer == IF Len(retained) = Limit THEN Tail(retained) ELSE retained
  IN /\ accepted + rejected < Limit + 3
     /\ retained' = IF ok THEN Append(buffer, row) ELSE retained
     /\ accepted' = IF ok THEN accepted + 1 ELSE accepted
     /\ rejected' = IF ok THEN rejected ELSE rejected + 1
     /\ latestOK' = ok

Reset == retained' = <<>> /\ accepted' = 0 /\ rejected' = 0 /\ latestOK' = FALSE
Next == Reset \/ (\E h \in {1, 2}, valid \in BOOLEAN : Record(h, valid))
Bounded == Len(retained) = (IF accepted < Limit THEN accepted ELSE Limit)
Consistent == \A i \in 1..Len(retained) :
                /\ retained[i].hash = Head(retained).hash
                /\ retained[i].index = accepted - Len(retained) + i
                /\ retained[i].first = (retained[i].index - 1) % 2
RejectKeepsHistory == [][(~latestOK' /\ rejected' > 0) => UNCHANGED <<retained, accepted>>]_vars
=============================================================================
