while true; do
  for p in car-daemon01 car-ui-trend; do
    pid=$(pidof $p)
    if [ -n "$pid" ]; then
      echo "$(date +%H:%M:%S) $p $(grep VmRSS /proc/$pid/status)"
    else
      echo "$(date +%H:%M:%S) $p 未运行"
    fi
  done
  echo "---"
  sleep 60
done | tee /tmp/rss.log