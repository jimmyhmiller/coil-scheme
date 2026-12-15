(define (escape-at n)
  (%block done
    (do ((i 0 (+ i 1))) ((= i 10) 'exhausted)
      (%block next
        (if (odd? i) (next #f))
        (if (= i n) (done (list 'found i)))))))
(write (escape-at 8)) (newline)
(write (escape-at 7)) (newline)
(write (+ 2 (%block outer
              (+ 3 (%block inner (outer 40) 1)))))
(newline)
(write (%block same
         (list (%block same (same 5)) 6)))
(newline)
(write (%block unused (let ((x 1)) (+ x 2))))
(newline)
;; Inlined procedures and named lets have their own return point.
(write (+ 1 (let loop ((n 100000))
              (%block leave
                (if (= n 0) (leave 41))
                (loop (- n 1))))))
(newline)
(write (let ((seen #f))
         (define (visit n)
           (%block done
             (if (= n 0) (done (set! seen 'done)))
             (visit (- n 1))))
         (visit 50)
         seen))
(newline)
