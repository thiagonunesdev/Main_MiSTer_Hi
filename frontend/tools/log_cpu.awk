# CPU use during games, from the log of fe_log.sh (user and system ticks of every thread, each 5 s).
# usage: awk -f log_cpu.awk system.txt
# Counts only the time with the menu closed. The first thread is the main loop, which the official
# program has too and which never sleeps; the others are what the frontend adds.
/^=====/ { b=$6; prev="" }
/ core / { up=$3; core=$5; pid=$7; s=$0; sub(/^[^\[]*\[/,"",s); sub(/ *\].*/,"",s); n=split(s,t," "); o=0; for(i=1;i<=n;i++){v=t[i];sub(/^[A-Z]/,"",v);split(v,a,"/");c=a[1]+a[2]; if(i==1)m=c; else o+=c}
 live = $0 ~ /menu 0/; k=core" "pid; if(k==prev && n==pn && live && plive && up>pup){T[core]+=up-pup;M[core]+=m-pm;O[core]+=o-po; if((o-po)>mx[core])mx[core]=o-po; N[core]++}
 prev=k;pm=m;po=o;pup=up;pn=n;plive=live}
END{for(c in T)printf "%-10s %6d s  main loop %5.1f%%  everything else %6.3f%% of one core, worst 5 s: %.2f%%\n",c,T[c],M[c]/T[c],O[c]/T[c],mx[c]/5}
