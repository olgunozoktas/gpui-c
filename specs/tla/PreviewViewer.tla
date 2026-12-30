-------------------------- MODULE PreviewViewer --------------------------
EXTENDS Naturals, Sequences

(*
 * Three previews in document order, all filter subsets, one native modal.
 * A theme event represents a resolved local or external preference. Storage
 * arbitration is modeled in ThemeSync. Assume the trigger stays attached
 * and the background is inert. Omit loading, DOM events and paint timing.
 *)
Cards == 1..3
FilterFocus == 0
DialogFocus == 4
Themes == {"light", "dark"}
Visible(s) == SelectSeq(<<1, 2, 3>>, LAMBDA id : id \in s)

VARIABLES matches, gallery, position, opener, focus, theme, previewTheme
vars == <<matches, gallery, position, opener, focus, theme, previewTheme>>
Active == position # 0

Init ==
    /\ matches = Cards
    /\ gallery = <<>>
    /\ position = 0
    /\ opener = 0
    /\ focus = FilterFocus
    /\ theme \in Themes
    /\ previewTheme = "none"

Filter ==
    /\ ~Active
    /\ matches' \in SUBSET Cards
    /\ focus' = FilterFocus
    /\ UNCHANGED <<gallery, position, opener, theme, previewTheme>>

Open ==
    /\ ~Active
    /\ gallery' = Visible(matches)
    /\ position' \in DOMAIN gallery'
    /\ opener' = gallery'[position']
    /\ focus' = DialogFocus
    /\ previewTheme' = theme
    /\ UNCHANGED <<matches, theme>>

Step(delta) ==
    /\ Active
    /\ position' = 1 + ((position - 1 + delta) % Len(gallery))
    /\ UNCHANGED <<matches, gallery, opener, focus, theme, previewTheme>>

Sync ==
    /\ theme' \in Themes
    /\ previewTheme' = IF Active THEN theme' ELSE "none"
    /\ UNCHANGED <<matches, gallery, position, opener, focus>>

Close ==
    /\ Active
    /\ focus' = opener
    /\ gallery' = <<>>
    /\ position' = 0
    /\ opener' = 0
    /\ previewTheme' = "none"
    /\ UNCHANGED <<matches, theme>>

Next == Filter \/ Open \/ Step(1) \/ Step(Len(gallery) - 1) \/ Sync \/ Close

Consistent ==
    /\ matches \subseteq Cards
    /\ theme \in Themes
    /\ IF Active
       THEN /\ gallery = Visible(matches)
            /\ position \in DOMAIN gallery
            /\ opener \in matches
            /\ focus = DialogFocus
            /\ previewTheme = theme
       ELSE /\ gallery = <<>>
            /\ opener = 0
            /\ focus \in matches \cup {FilterFocus}
            /\ previewTheme = "none"

Lifecycle ==
    [][ /\ (~Active /\ Active') => gallery'[position'] = opener'
        /\ (Active /\ Active') => UNCHANGED <<matches, gallery, opener>>
        /\ (Active /\ ~Active') => (focus' = opener /\ UNCHANGED matches)
        /\ (theme # theme') => UNCHANGED <<position, focus>>
      ]_vars

Wrap ==
    [][ Active =>
          /\ (Step(1) => position' = IF position = Len(gallery) THEN 1 ELSE position + 1)
          /\ (Step(Len(gallery) - 1) =>
                position' = IF position = 1 THEN Len(gallery) ELSE position - 1)
      ]_vars
=========================================================================
