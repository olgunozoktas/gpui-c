-------------------------- MODULE PreviewViewer --------------------------
EXTENDS Naturals, Sequences

(*
 * Three previews in document order, all filter subsets, one native modal.
 * A theme event represents a resolved local or external preference. Storage
 * arbitration is modeled in ThemeSync. Assume the trigger stays attached
 * and the background is inert. Compact represents a frame too small to
 * fit the preview. Actual size is observable only while the dialog is open.
 * Omit loading, DOM events and paint timing.
 *)
Cards == 1..3
FilterFocus == 0
DialogFocus == 4
SizeFocus == 5
Themes == {"light", "dark"}
Visible(s) == SelectSeq(<<1, 2, 3>>, LAMBDA id : id \in s)

VARIABLES matches, gallery, position, opener, focus, theme, previewTheme, compact, actual
vars == <<matches, gallery, position, opener, focus, theme, previewTheme, compact, actual>>
Active == position # 0
SizeVisible == Active /\ (compact \/ actual \/ focus = SizeFocus)

Init ==
    /\ compact \in BOOLEAN
    /\ actual = FALSE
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
    /\ UNCHANGED <<gallery, position, opener, theme, previewTheme, compact, actual>>

Open ==
    /\ ~Active
    /\ gallery' = Visible(matches)
    /\ position' \in DOMAIN gallery'
    /\ opener' = gallery'[position']
    /\ focus' = DialogFocus
    /\ previewTheme' = theme
    /\ actual' = FALSE
    /\ UNCHANGED <<matches, theme, compact>>

Step(delta) ==
    /\ Active
    /\ position' = 1 + ((position - 1 + delta) % Len(gallery))
    /\ UNCHANGED <<matches, gallery, opener, focus, theme, previewTheme, compact, actual>>

Resize ==
    /\ compact' = ~compact
    /\ UNCHANGED <<matches, gallery, position, opener, focus, theme, previewTheme, actual>>

MoveFocus ==
    /\ Active
    /\ focus' = IF focus = SizeFocus THEN DialogFocus ELSE SizeFocus
    /\ focus' = SizeFocus => SizeVisible
    /\ UNCHANGED <<matches, gallery, position, opener, theme, previewTheme, compact, actual>>

ToggleSize ==
    /\ SizeVisible
    /\ actual' = ~actual
    /\ UNCHANGED <<matches, gallery, position, opener, focus, theme, previewTheme, compact>>

Sync ==
    /\ theme' \in Themes
    /\ previewTheme' = IF Active THEN theme' ELSE "none"
    /\ UNCHANGED <<matches, gallery, position, opener, focus, compact, actual>>

Close ==
    /\ Active
    /\ focus' = opener
    /\ gallery' = <<>>
    /\ position' = 0
    /\ opener' = 0
    /\ previewTheme' = "none"
    /\ actual' = FALSE
    /\ UNCHANGED <<matches, theme, compact>>

Next ==
    \/ Filter \/ Open \/ Step(1) \/ Step(Len(gallery) - 1) \/ Sync \/ Close
    \/ Resize \/ MoveFocus \/ ToggleSize

Consistent ==
    /\ compact \in BOOLEAN
    /\ actual \in BOOLEAN
    /\ matches \subseteq Cards
    /\ theme \in Themes
    /\ IF Active
       THEN /\ gallery = Visible(matches)
            /\ position \in DOMAIN gallery
            /\ opener \in matches
            /\ focus \in {DialogFocus, SizeFocus}
            /\ (compact \/ actual \/ focus = SizeFocus) => ENABLED ToggleSize
            /\ previewTheme = theme
       ELSE /\ ~actual
            /\ gallery = <<>>
            /\ opener = 0
            /\ focus \in matches \cup {FilterFocus}
            /\ previewTheme = "none"

Lifecycle ==
    [][ /\ (~Active /\ Active') => gallery'[position'] = opener'
        /\ (Active /\ Active') => UNCHANGED <<matches, gallery, opener>>
        /\ (Active /\ ~Active') => (focus' = opener /\ UNCHANGED matches)
        /\ (~Active /\ Active') => ~actual'
        /\ (theme # theme' \/ compact # compact') => UNCHANGED <<position, focus, actual>>
        /\ (position # position' /\ Active /\ Active') => UNCHANGED actual
      ]_vars

Wrap ==
    [][ Active =>
          /\ (Step(1) => position' = IF position = Len(gallery) THEN 1 ELSE position + 1)
          /\ (Step(Len(gallery) - 1) =>
                position' = IF position = 1 THEN Len(gallery) ELSE position - 1)
      ]_vars
=========================================================================
