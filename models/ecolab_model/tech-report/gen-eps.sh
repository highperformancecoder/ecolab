cat >$1-eps.tex <<EOF
\documentclass{article}
\usepackage{pstricks,pst-grad,pst-eps,pst-text,epsf}
\begin{document}
\TeXtoEPS
\input{$i}
\endTeXtoEPS
\end{document}
EOF
latex $1-eps.tex
dvips -E -o ${1%%.tex}.eps $1-eps.dvi

