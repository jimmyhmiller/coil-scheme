; equal? on lists too long to compare by recursion. Not run under stress:
; building them there copies the list so far at every allocation.
(display (equal? (make-list 200000 1) (make-list 200000 1))) (newline)
