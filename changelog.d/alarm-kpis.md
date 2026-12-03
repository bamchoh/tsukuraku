**Added**

- Alarm management, part 3 of #371: `"kpis": true` on the alarm summary shows the numbers of alarm management for the span
  chosen, each with its target (ISA-18.2 / EEMUA 191) and red when over it - alarms a day (144), the most in 10 minutes (10),
  the share of time in floods (under 1 %), chattering alarms (0) and standing alarms (5). Messages (`"ack": false`) are not
  counted. In the designer: "Alarm summary" > kpis.
