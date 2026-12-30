--------------------------- MODULE AccountEdits ----------------------------
EXTENDS Naturals, Sequences
CONSTANT ByteLimit, CountLimit, EventLimit
VARIABLES form, expected

\* One native edit at a time. Width 0 abstracts a decoding or repertoire
\* failure anywhere in the event. UTF-8 decoding itself is outside the model.
Fields == {"email", "password"}
Widths == 0..3
Events == {<<>>} \cup {<<x>> : x \in Widths}
          \cup {<<x,y>> : x,y \in Widths}

\* Email bytes are lead widths followed by continuation markers.
Encode(w) == [i \in 1..w |-> IF i = 1 THEN w ELSE 0]
RECURSIVE Bytes(_)
Bytes(s) == IF s = <<>> THEN <<>> ELSE Encode(Head(s)) \o Bytes(Tail(s))

Init ==
    /\ form \in {[email |-> <<>>, count |-> 0, errors |-> errors, success |-> ok] :
                errors \in SUBSET Fields, ok \in BOOLEAN}
    /\ form.success => form.errors = {}
    /\ expected = form

Changed(old, field, email, count) ==
    [email |-> email, count |-> count, errors |-> old.errors \ {field}, success |-> FALSE]

\* Validate the complete event before committing either field.
Insert(f, e) ==
    LET b == Bytes(e)
    IN IF e = <<>> \/ (\E i \in DOMAIN e : e[i] = 0) \/ Len(b) > EventLimit
       THEN form
       ELSE IF f = "email"
            THEN IF Len(form.email) + Len(b) > ByteLimit THEN form
                 ELSE Changed(form, f, form.email \o b, form.count)
            ELSE IF form.count + Len(e) > CountLimit THEN form
                 ELSE Changed(form, f, form.email, form.count + Len(e))

Erase(f) ==
    IF f = "password"
    THEN IF form.count = 0 THEN form
         ELSE Changed(form, f, form.email, form.count - 1)
    ELSE IF form.email = <<>> THEN form
         ELSE LET leads == {i \in DOMAIN form.email : form.email[i] # 0}
                  last == CHOOSE i \in leads : \A j \in leads : j <= i
              IN Changed(form, f, SubSeq(form.email, 1, last - 1), form.count)

\* Reference email holds scalar widths. The password has only a count
\* in both representations. Rejections and empty backspaces preserve
\* the entire previous record, including any outstanding feedback.
Reference(f, e, erase) ==
    LET a == expected
        size == IF f = "email" THEN Len(a.email) ELSE a.count
        width == CASE Len(e) = 0 -> 0
                   [] Len(e) = 1 -> e[1]
                   [] OTHER -> e[1] + e[2]
        allowed == /\ width \in 1..EventLimit
                   /\ \A i \in DOMAIN e : e[i] \in 1..3
                   /\ IF f = "email" THEN width <= ByteLimit - Len(Bytes(a.email))
                      ELSE Len(e) <= CountLimit - size
    IN IF (IF erase THEN size = 0 ELSE ~allowed) THEN a
       ELSE [email |-> IF f # "email" THEN a.email
                       ELSE IF erase THEN SubSeq(a.email, 1, size - 1) ELSE a.email \o e,
             count |-> IF f # "password" THEN a.count
                       ELSE IF erase THEN size - 1 ELSE size + Len(e),
             errors |-> a.errors \ {f}, success |-> FALSE]

Next ==
    \E f \in Fields :
        \/ /\ form' = Erase(f)
           /\ expected' = Reference(f, <<>>, TRUE)
        \/ \E e \in Events :
              /\ form' = Insert(f, e)
              /\ expected' = Reference(f, e, FALSE)

AtomicEdits ==
    /\ form = [expected EXCEPT !.email = Bytes(@)]
    /\ Len(form.email) <= ByteLimit
    /\ form.count \in 0..CountLimit
============================================================================
