create_clock -period 10.00                           core_clk
create_clock -period 4.000000                       cpu_clk
# Official Bmb clock crossings connect CPU250 to peripheral/memory100.
# Every CPU<->core path is an official synchronizer/FIFO/toggle crossing.
# Keep finite SETUP bounds; cut only HOLD at asynchronous receiving stages.
# 4ns bounds one CPU250 cycle; source periods are4.000000ns/10ns; post-route clock skew/data paths
# and synchronizer skew must also be checked before any SRAM programming.
set_max_delay -from [get_clocks {cpu_clk}] -to [get_clocks {core_clk}] 4.000
set_max_delay -from [get_clocks {core_clk}] -to [get_clocks {cpu_clk}] 4.000
set_false_path -hold -from [get_clocks {cpu_clk}] -to [get_clocks {core_clk}]
set_false_path -hold -from [get_clocks {core_clk}] -to [get_clocks {cpu_clk}]
create_clock -period 2.50                           sdram_clk
create_clock -period 2.50                           rx_cal_clk
create_clock -period 2.50                           tx_cal_clk
create_clock -period 2.5000                         tx_cal_clk_90edge

set_clock_groups -group {core_clk cpu_clk}
set_clock_groups    -group  {   sdram_clk     }
set_clock_groups    -group  {   rx_cal_clk    }
set_clock_groups    -group  {   tx_cal_clk    }


# GPIO Constraints
####################
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {i_arstn}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {i_arstn}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {io_jtag_tck}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {io_jtag_tck}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {io_jtag_tdi}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {io_jtag_tdi}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {io_jtag_tms}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {io_jtag_tms}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {system_uart_0_io_rxd}]
# set_input_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {system_uart_0_io_rxd}]
# set_output_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {io_jtag_tdo}]
# set_output_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {io_jtag_tdo}]
# set_output_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {system_uart_0_io_txd}]
# set_output_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {system_uart_0_io_txd}]

# NR1 Observe register.launch ONLY: --jtag_khz 6000, nominal6MHz.
# Not arbitrary debug speed / physical jitter or duty validation; no new false path.
create_clock -period 166.666666667 -name jtag_inst1_TCK [get_ports {jtag_inst1_TCK}]

# JTAG Constraints
####################
# create_clock -period <USER_PERIOD> [get_ports {jtag_inst1_TCK}]
set_output_delay -clock jtag_inst1_TCK -max 1.519 [get_ports {jtag_inst1_TDO}]
set_output_delay -clock jtag_inst1_TCK -min 0.495 [get_ports {jtag_inst1_TDO}]
set_input_delay -clock_fall -clock jtag_inst1_TCK -max 0.144 [get_ports {jtag_inst1_CAPTURE}]
set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.077 [get_ports {jtag_inst1_CAPTURE}]
set_input_delay -clock_fall -clock jtag_inst1_TCK -max 0.234 [get_ports {jtag_inst1_SEL}]
set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.025 [get_ports {jtag_inst1_SEL}]
set_input_delay -clock_fall -clock jtag_inst1_TCK -max 0.197 [get_ports {jtag_inst1_SHIFT}]
set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.055 [get_ports {jtag_inst1_SHIFT}]
# JTAG Constraints (extra... not used by current Efinity debug tools)
# create_clock -period <USER_PERIOD> [get_ports {jtag_inst1_DRCK}]
# set_input_delay -clock_fall -clock jtag_inst1_TCK -max 0.322 [get_ports {jtag_inst1_RUNTEST}]
# set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.187 [get_ports {jtag_inst1_RUNTEST}]
# Create separate clock groups for JTAG clocks. Remove DRCK clock from the list below if it is not defined.
# set_clock_groups -asynchronous -group {jtag_inst1_TCK jtag_inst1_DRCK}

# HSIO GPIO Constraints
#########################
create_clock -period 40.000 [get_ports {clk_25m}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~95}] -max 0.302 [get_ports {ddr_addr[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~95}] -min -0.140 [get_ports {ddr_addr[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~36}] -max 0.302 [get_ports {ddr_addr[1]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~36}] -min -0.140 [get_ports {ddr_addr[1]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~70}] -max 0.302 [get_ports {ddr_addr[2]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~70}] -min -0.140 [get_ports {ddr_addr[2]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~50~1}] -max 0.302 [get_ports {ddr_addr[3]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~50~1}] -min -0.140 [get_ports {ddr_addr[3]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~25}] -max 0.302 [get_ports {ddr_addr[4]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~25}] -min -0.140 [get_ports {ddr_addr[4]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~142~1}] -max 0.302 [get_ports {ddr_addr[5]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~142~1}] -min -0.140 [get_ports {ddr_addr[5]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~59}] -max 0.302 [get_ports {ddr_addr[6]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~59}] -min -0.140 [get_ports {ddr_addr[6]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~110}] -max 0.302 [get_ports {ddr_addr[7]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~110}] -min -0.140 [get_ports {ddr_addr[7]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~26}] -max 0.302 [get_ports {ddr_addr[8]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~26}] -min -0.140 [get_ports {ddr_addr[8]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~127}] -max 0.302 [get_ports {ddr_addr[9]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~127}] -min -0.140 [get_ports {ddr_addr[9]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~138}] -max 0.302 [get_ports {ddr_addr[10]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~138}] -min -0.140 [get_ports {ddr_addr[10]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~60}] -max 0.302 [get_ports {ddr_addr[11]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~60}] -min -0.140 [get_ports {ddr_addr[11]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~35}] -max 0.302 [get_ports {ddr_addr[12]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~35}] -min -0.140 [get_ports {ddr_addr[12]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~71}] -max 0.302 [get_ports {ddr_addr[13]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~71}] -min -0.140 [get_ports {ddr_addr[13]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~74~1}] -max 0.302 [get_ports {ddr_ba[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~74~1}] -min -0.140 [get_ports {ddr_ba[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~132~1}] -max 0.302 [get_ports {ddr_ba[1]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~132~1}] -min -0.140 [get_ports {ddr_ba[1]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~126}] -max 0.302 [get_ports {ddr_ba[2]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~126}] -min -0.140 [get_ports {ddr_ba[2]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~49}] -max 0.302 [get_ports {ddr_cas_n}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~49}] -min -0.140 [get_ports {ddr_cas_n}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~149}] -max 0.302 [get_ports {ddr_ck_lo ddr_ck_hi}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~149}] -min -0.140 [get_ports {ddr_ck_lo ddr_ck_hi}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~123~1}] -max 0.302 [get_ports {ddr_cke[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~123~1}] -min -0.140 [get_ports {ddr_cke[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~95~1}] -max 0.302 [get_ports {ddr_cs_n[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~95~1}] -min -0.140 [get_ports {ddr_cs_n[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~131~1}] -max 0.302 [get_ports {ddr_dm_lo[0] ddr_dm_hi[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~131~1}] -min -0.140 [get_ports {ddr_dm_lo[0] ddr_dm_hi[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~83~1}] -max 0.302 [get_ports {ddr_dm_lo[1] ddr_dm_hi[1]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~83~1}] -min -0.140 [get_ports {ddr_dm_lo[1] ddr_dm_hi[1]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~73~1}] -max 0.302 [get_ports {ddr_odt[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~73~1}] -min -0.140 [get_ports {ddr_odt[0]}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~48}] -max 0.302 [get_ports {ddr_ras_n}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~48}] -min -0.140 [get_ports {ddr_ras_n}]
# set_output_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -max <MAX CALCULATION> [get_ports {ddr_reset_n}]
# set_output_delay -clock <CLOCK> [-reference_pin <clkout_pad>] -min <MIN CALCULATION> [get_ports {ddr_reset_n}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~94}] -max 0.302 [get_ports {ddr_we_n}]
set_output_delay -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~94}] -min -0.140 [get_ports {ddr_we_n}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~148~1}] -max 0.476 [get_ports {ddr_dq_in_lo[0] ddr_dq_in_hi[0]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~148~1}] -min 0.276 [get_ports {ddr_dq_in_lo[0] ddr_dq_in_hi[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~150~1}] -max 0.302 [get_ports {ddr_dq_out_lo[0] ddr_dq_out_hi[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~150~1}] -min -0.140 [get_ports {ddr_dq_out_lo[0] ddr_dq_out_hi[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~150~1}] -max 0.302 [get_ports {ddr_dq_oe[0]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~150~1}] -min -0.140 [get_ports {ddr_dq_oe[0]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~157~1}] -max 0.476 [get_ports {ddr_dq_in_lo[1] ddr_dq_in_hi[1]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~157~1}] -min 0.276 [get_ports {ddr_dq_in_lo[1] ddr_dq_in_hi[1]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~159~1}] -max 0.302 [get_ports {ddr_dq_out_lo[1] ddr_dq_out_hi[1]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~159~1}] -min -0.140 [get_ports {ddr_dq_out_lo[1] ddr_dq_out_hi[1]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~159~1}] -max 0.302 [get_ports {ddr_dq_oe[1]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~159~1}] -min -0.140 [get_ports {ddr_dq_oe[1]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~164~1}] -max 0.476 [get_ports {ddr_dq_in_lo[2] ddr_dq_in_hi[2]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~164~1}] -min 0.276 [get_ports {ddr_dq_in_lo[2] ddr_dq_in_hi[2]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~166~1}] -max 0.302 [get_ports {ddr_dq_out_lo[2] ddr_dq_out_hi[2]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~166~1}] -min -0.140 [get_ports {ddr_dq_out_lo[2] ddr_dq_out_hi[2]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~166~1}] -max 0.302 [get_ports {ddr_dq_oe[2]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~166~1}] -min -0.140 [get_ports {ddr_dq_oe[2]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~149~1}] -max 0.476 [get_ports {ddr_dq_in_lo[3] ddr_dq_in_hi[3]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~149~1}] -min 0.276 [get_ports {ddr_dq_in_lo[3] ddr_dq_in_hi[3]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~151~1}] -max 0.302 [get_ports {ddr_dq_out_lo[3] ddr_dq_out_hi[3]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~151~1}] -min -0.140 [get_ports {ddr_dq_out_lo[3] ddr_dq_out_hi[3]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~151~1}] -max 0.302 [get_ports {ddr_dq_oe[3]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~151~1}] -min -0.140 [get_ports {ddr_dq_oe[3]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~189~1}] -max 0.476 [get_ports {ddr_dq_in_lo[4] ddr_dq_in_hi[4]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~189~1}] -min 0.276 [get_ports {ddr_dq_in_lo[4] ddr_dq_in_hi[4]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~191~1}] -max 0.302 [get_ports {ddr_dq_out_lo[4] ddr_dq_out_hi[4]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~191~1}] -min -0.140 [get_ports {ddr_dq_out_lo[4] ddr_dq_out_hi[4]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~191~1}] -max 0.302 [get_ports {ddr_dq_oe[4]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~191~1}] -min -0.140 [get_ports {ddr_dq_oe[4]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~156~1}] -max 0.476 [get_ports {ddr_dq_in_lo[5] ddr_dq_in_hi[5]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~156~1}] -min 0.276 [get_ports {ddr_dq_in_lo[5] ddr_dq_in_hi[5]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~158~1}] -max 0.302 [get_ports {ddr_dq_out_lo[5] ddr_dq_out_hi[5]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~158~1}] -min -0.140 [get_ports {ddr_dq_out_lo[5] ddr_dq_out_hi[5]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~158~1}] -max 0.302 [get_ports {ddr_dq_oe[5]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~158~1}] -min -0.140 [get_ports {ddr_dq_oe[5]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~165~1}] -max 0.476 [get_ports {ddr_dq_in_lo[6] ddr_dq_in_hi[6]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~165~1}] -min 0.276 [get_ports {ddr_dq_in_lo[6] ddr_dq_in_hi[6]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~167~1}] -max 0.302 [get_ports {ddr_dq_out_lo[6] ddr_dq_out_hi[6]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~167~1}] -min -0.140 [get_ports {ddr_dq_out_lo[6] ddr_dq_out_hi[6]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~167~1}] -max 0.302 [get_ports {ddr_dq_oe[6]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~167~1}] -min -0.140 [get_ports {ddr_dq_oe[6]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~188~1}] -max 0.476 [get_ports {ddr_dq_in_lo[7] ddr_dq_in_hi[7]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~188~1}] -min 0.276 [get_ports {ddr_dq_in_lo[7] ddr_dq_in_hi[7]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~190~1}] -max 0.302 [get_ports {ddr_dq_out_lo[7] ddr_dq_out_hi[7]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~190~1}] -min -0.140 [get_ports {ddr_dq_out_lo[7] ddr_dq_out_hi[7]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~190~1}] -max 0.302 [get_ports {ddr_dq_oe[7]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~190~1}] -min -0.140 [get_ports {ddr_dq_oe[7]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~82~1}] -max 0.476 [get_ports {ddr_dq_in_lo[8] ddr_dq_in_hi[8]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~82~1}] -min 0.276 [get_ports {ddr_dq_in_lo[8] ddr_dq_in_hi[8]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~84~1}] -max 0.302 [get_ports {ddr_dq_out_lo[8] ddr_dq_out_hi[8]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~84~1}] -min -0.140 [get_ports {ddr_dq_out_lo[8] ddr_dq_out_hi[8]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~84~1}] -max 0.302 [get_ports {ddr_dq_oe[8]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~84~1}] -min -0.140 [get_ports {ddr_dq_oe[8]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~39~1}] -max 0.476 [get_ports {ddr_dq_in_lo[9] ddr_dq_in_hi[9]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~39~1}] -min 0.276 [get_ports {ddr_dq_in_lo[9] ddr_dq_in_hi[9]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~41~1}] -max 0.302 [get_ports {ddr_dq_out_lo[9] ddr_dq_out_hi[9]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~41~1}] -min -0.140 [get_ports {ddr_dq_out_lo[9] ddr_dq_out_hi[9]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~41~1}] -max 0.302 [get_ports {ddr_dq_oe[9]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~41~1}] -min -0.140 [get_ports {ddr_dq_oe[9]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~22~1}] -max 0.476 [get_ports {ddr_dq_in_lo[10] ddr_dq_in_hi[10]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~22~1}] -min 0.276 [get_ports {ddr_dq_in_lo[10] ddr_dq_in_hi[10]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~24~1}] -max 0.302 [get_ports {ddr_dq_out_lo[10] ddr_dq_out_hi[10]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~24~1}] -min -0.140 [get_ports {ddr_dq_out_lo[10] ddr_dq_out_hi[10]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~24~1}] -max 0.302 [get_ports {ddr_dq_oe[10]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~24~1}] -min -0.140 [get_ports {ddr_dq_oe[10]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~92~1}] -max 0.476 [get_ports {ddr_dq_in_lo[11] ddr_dq_in_hi[11]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~92~1}] -min 0.276 [get_ports {ddr_dq_in_lo[11] ddr_dq_in_hi[11]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~94~1}] -max 0.302 [get_ports {ddr_dq_out_lo[11] ddr_dq_out_hi[11]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~94~1}] -min -0.140 [get_ports {ddr_dq_out_lo[11] ddr_dq_out_hi[11]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~94~1}] -max 0.302 [get_ports {ddr_dq_oe[11]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~94~1}] -min -0.140 [get_ports {ddr_dq_oe[11]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~23~1}] -max 0.476 [get_ports {ddr_dq_in_lo[12] ddr_dq_in_hi[12]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~23~1}] -min 0.276 [get_ports {ddr_dq_in_lo[12] ddr_dq_in_hi[12]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~25~1}] -max 0.302 [get_ports {ddr_dq_out_lo[12] ddr_dq_out_hi[12]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~25~1}] -min -0.140 [get_ports {ddr_dq_out_lo[12] ddr_dq_out_hi[12]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~25~1}] -max 0.302 [get_ports {ddr_dq_oe[12]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~25~1}] -min -0.140 [get_ports {ddr_dq_oe[12]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~38~1}] -max 0.476 [get_ports {ddr_dq_in_lo[13] ddr_dq_in_hi[13]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~38~1}] -min 0.276 [get_ports {ddr_dq_in_lo[13] ddr_dq_in_hi[13]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~40~1}] -max 0.302 [get_ports {ddr_dq_out_lo[13] ddr_dq_out_hi[13]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~40~1}] -min -0.140 [get_ports {ddr_dq_out_lo[13] ddr_dq_out_hi[13]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~40~1}] -max 0.302 [get_ports {ddr_dq_oe[13]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~40~1}] -min -0.140 [get_ports {ddr_dq_oe[13]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~11~1}] -max 0.476 [get_ports {ddr_dq_in_lo[14] ddr_dq_in_hi[14]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~11~1}] -min 0.276 [get_ports {ddr_dq_in_lo[14] ddr_dq_in_hi[14]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~13~1}] -max 0.302 [get_ports {ddr_dq_out_lo[14] ddr_dq_out_hi[14]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~13~1}] -min -0.140 [get_ports {ddr_dq_out_lo[14] ddr_dq_out_hi[14]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~13~1}] -max 0.302 [get_ports {ddr_dq_oe[14]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~13~1}] -min -0.140 [get_ports {ddr_dq_oe[14]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~12~1}] -max 0.476 [get_ports {ddr_dq_in_lo[15] ddr_dq_in_hi[15]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~12~1}] -min 0.276 [get_ports {ddr_dq_in_lo[15] ddr_dq_in_hi[15]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~14~1}] -max 0.302 [get_ports {ddr_dq_out_lo[15] ddr_dq_out_hi[15]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~14~1}] -min -0.140 [get_ports {ddr_dq_out_lo[15] ddr_dq_out_hi[15]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~14~1}] -max 0.302 [get_ports {ddr_dq_oe[15]}]
set_output_delay -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~14~1}] -min -0.140 [get_ports {ddr_dq_oe[15]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~172~1}] -max 0.476 [get_ports {ddr_dqs_in_lo[0] ddr_dqs_in_hi[0]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~172~1}] -min 0.276 [get_ports {ddr_dqs_in_lo[0] ddr_dqs_in_hi[0]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~174~1}] -max 0.302 [get_ports {ddr_dqs_out_lo[0] ddr_dqs_out_hi[0]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~174~1}] -min -0.140 [get_ports {ddr_dqs_out_lo[0] ddr_dqs_out_hi[0]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~174~1}] -max 0.302 [get_ports {ddr_dqs_oe[0]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~174~1}] -min -0.140 [get_ports {ddr_dqs_oe[0]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~175~1}] -max 0.302 [get_ports {ddr_dqs_oe_n[0]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~175~1}] -min -0.140 [get_ports {ddr_dqs_oe_n[0]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~30~1}] -max 0.476 [get_ports {ddr_dqs_in_lo[1] ddr_dqs_in_hi[1]}]
set_input_delay -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~30~1}] -min 0.276 [get_ports {ddr_dqs_in_lo[1] ddr_dqs_in_hi[1]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~32~1}] -max 0.302 [get_ports {ddr_dqs_out_lo[1] ddr_dqs_out_hi[1]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~32~1}] -min -0.140 [get_ports {ddr_dqs_out_lo[1] ddr_dqs_out_hi[1]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~32~1}] -max 0.302 [get_ports {ddr_dqs_oe[1]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~32~1}] -min -0.140 [get_ports {ddr_dqs_oe[1]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~33~1}] -max 0.302 [get_ports {ddr_dqs_oe_n[1]}]
set_output_delay -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~33~1}] -min -0.140 [get_ports {ddr_dqs_oe_n[1]}]

# Clockout Interface
######################
# ddr_addr[0] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~95}]
# ddr_addr[10] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~138}]
# ddr_addr[11] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~60}]
# ddr_addr[12] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~35}]
# ddr_addr[13] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~71}]
# ddr_addr[14] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~109}]
# ddr_addr[15] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~143~1}]
# ddr_addr[1] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~36}]
# ddr_addr[2] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~70}]
# ddr_addr[3] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~50~1}]
# ddr_addr[4] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~25}]
# ddr_addr[5] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~142~1}]
# ddr_addr[6] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~59}]
# ddr_addr[7] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~110}]
# ddr_addr[8] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~26}]
# ddr_addr[9] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~127}]
# ddr_ba[0] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~74~1}]
# ddr_ba[1] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~132~1}]
# ddr_ba[2] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~126}]
# ddr_cas_n -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~49}]
# ddr_ck -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~149}]
# ddr_cke[0] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~123~1}]
# ddr_cs_n[0] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~95~1}]
# ddr_dm[0] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~131~1}]
# ddr_dm[1] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~83~1}]
# ddr_dq[0] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~148~1}]
# ddr_dq[0] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~150~1}]
# ddr_dq[10] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~22~1}]
# ddr_dq[10] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~24~1}]
# ddr_dq[11] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~92~1}]
# ddr_dq[11] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~94~1}]
# ddr_dq[12] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~23~1}]
# ddr_dq[12] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~25~1}]
# ddr_dq[13] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~38~1}]
# ddr_dq[13] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~40~1}]
# ddr_dq[14] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~11~1}]
# ddr_dq[14] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~13~1}]
# ddr_dq[15] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~12~1}]
# ddr_dq[15] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~14~1}]
# ddr_dq[1] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~157~1}]
# ddr_dq[1] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~159~1}]
# ddr_dq[2] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~164~1}]
# ddr_dq[2] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~166~1}]
# ddr_dq[3] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~149~1}]
# ddr_dq[3] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~151~1}]
# ddr_dq[4] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~189~1}]
# ddr_dq[4] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~191~1}]
# ddr_dq[5] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~156~1}]
# ddr_dq[5] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~158~1}]
# ddr_dq[6] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~165~1}]
# ddr_dq[6] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~167~1}]
# ddr_dq[7] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~188~1}]
# ddr_dq[7] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~190~1}]
# ddr_dq[8] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~82~1}]
# ddr_dq[8] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~84~1}]
# ddr_dq[9] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~39~1}]
# ddr_dq[9] -clock tx_cal_clk_90edge -reference_pin [get_ports {tx_cal_clk_90edge~CLKOUT~41~1}]
# ddr_dqs[0] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~172~1}]
# ddr_dqs[0] -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~174~1}]
# ddr_dqs[0] -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~175~1}]
# ddr_dqs[1] -clock rx_cal_clk -reference_pin [get_ports {rx_cal_clk~CLKOUT~30~1}]
# ddr_dqs[1] -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~32~1}]
# ddr_dqs[1] -clock tx_cal_clk -reference_pin [get_ports {tx_cal_clk~CLKOUT~33~1}]
# ddr_odt[0] -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~73~1}]
# ddr_ras_n -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~48}]
# ddr_we_n -clock sdram_clk -reference_pin [get_ports {sdram_clk~CLKOUT~218~94}]
set_input_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~59}] -max 0.476 [get_ports {system_spi_0_io_data_0_IN}]
set_input_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~59}] -min 0.276 [get_ports {system_spi_0_io_data_0_IN}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~61}] -max 0.302 [get_ports {system_spi_0_io_data_0_OUT}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~61}] -min -0.140 [get_ports {system_spi_0_io_data_0_OUT}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~61}] -max 0.302 [get_ports {system_spi_0_io_data_0_OE}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~61}] -min -0.140 [get_ports {system_spi_0_io_data_0_OE}]
set_input_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~60}] -max 0.476 [get_ports {system_spi_0_io_data_1_IN}]
set_input_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~60}] -min 0.276 [get_ports {system_spi_0_io_data_1_IN}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~62}] -max 0.302 [get_ports {system_spi_0_io_data_1_OUT}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~62}] -min -0.140 [get_ports {system_spi_0_io_data_1_OUT}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~62}] -max 0.302 [get_ports {system_spi_0_io_data_1_OE}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~62}] -min -0.140 [get_ports {system_spi_0_io_data_1_OE}]

# HDMI clocks
create_clock -period 39.669 -name hdmi_tx_slow_clk [get_ports {hdmi_tx_slow_clk}]
create_clock -waveform {1.157 5.124} -period 7.934 -name hdmi_tx_fast_clk [get_ports {hdmi_tx_fast_clk}]

# LVDS Tx Constraints
#######################
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}] -max 0.435 [get_ports {tmds_clk_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}] -min -0.140 [get_ports {tmds_clk_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}] -max 0.435 [get_ports {tmds_clk_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}] -min -0.140 [get_ports {tmds_clk_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}] -max 0.483 [get_ports {tmds_clk_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}] -min -0.175 [get_ports {tmds_clk_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}] -max 0.435 [get_ports {tmds_data0_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}] -min -0.140 [get_ports {tmds_data0_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}] -max 0.435 [get_ports {tmds_data0_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}] -min -0.140 [get_ports {tmds_data0_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}] -max 0.483 [get_ports {tmds_data0_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}] -min -0.175 [get_ports {tmds_data0_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}] -max 0.435 [get_ports {tmds_data1_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}] -min -0.140 [get_ports {tmds_data1_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}] -max 0.435 [get_ports {tmds_data1_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}] -min -0.140 [get_ports {tmds_data1_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}] -max 0.483 [get_ports {tmds_data1_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}] -min -0.175 [get_ports {tmds_data1_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}] -max 0.435 [get_ports {tmds_data2_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}] -min -0.140 [get_ports {tmds_data2_o[*]}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}] -max 0.435 [get_ports {tmds_data2_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}] -min -0.140 [get_ports {tmds_data2_TX_OE}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}] -max 0.483 [get_ports {tmds_data2_TX_RST}]
set_output_delay -clock hdmi_tx_slow_clk -reference_pin [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}] -min -0.175 [get_ports {tmds_data2_TX_RST}]

# Clock Latency Constraints

# Current generated IO delays only for existing mapped top ports; no external PS2 budgets inferred.
# PROFILE_INACTIVE_VERIFIED_SOURCE_ONLY set_input_delay -clock_fall -clock jtag_inst1_TCK -max 0.759 [get_ports {jtag_inst1_RESET}]
# PROFILE_INACTIVE_VERIFIED_SOURCE_ONLY set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.401 [get_ports {jtag_inst1_RESET}]
# PROFILE_INACTIVE_VERIFIED_SOURCE_ONLY set_input_delay -clock_fall -clock jtag_inst1_TCK -max 0.176 [get_ports {jtag_inst1_UPDATE}]
# PROFILE_INACTIVE_VERIFIED_SOURCE_ONLY set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.074 [get_ports {jtag_inst1_UPDATE}]
# PROFILE_INACTIVE_VERIFIED_SOURCE_ONLY set_input_delay -clock_fall -clock jtag_inst1_TCK -max 1.190 [get_ports {jtag_inst1_DRCK}]
# PROFILE_INACTIVE_VERIFIED_SOURCE_ONLY set_input_delay -clock_fall -clock jtag_inst1_TCK -min 0.620 [get_ports {jtag_inst1_DRCK}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~31}] -max 0.302 [get_ports {system_spi_0_io_sclk_write}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~31}] -min -0.140 [get_ports {system_spi_0_io_sclk_write}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~30}] -max 0.302 [get_ports {system_spi_0_io_ss}]
set_output_delay -clock core_clk -reference_pin [get_ports {core_clk~CLKOUT~1~30}] -min -0.140 [get_ports {system_spi_0_io_ss}]

# SOURCE-ONLY backend observation; no timing exception or value is changed.
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a BEGIN"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 0 [llength [get_ports {core_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 1 [llength [get_ports {sdram_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 2 [llength [get_ports {rx_cal_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 3 [llength [get_ports {tx_cal_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 4 [llength [get_ports {tx_cal_clk_90edge}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 5 [llength [get_ports {jtag_inst1_TCK}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 6 [llength [get_clocks {jtag_inst1_TCK}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 7 [llength [get_ports {jtag_inst1_TDO}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 8 [llength [get_ports {jtag_inst1_CAPTURE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 9 [llength [get_ports {jtag_inst1_SEL}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 10 [llength [get_ports {jtag_inst1_SHIFT}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 11 [llength [get_ports {clk_25m}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 12 [llength [get_ports {sdram_clk~CLKOUT~218~95}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 13 [llength [get_ports {ddr_addr[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 14 [llength [get_clocks {sdram_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 15 [llength [get_ports {sdram_clk~CLKOUT~218~36}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 16 [llength [get_ports {ddr_addr[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 17 [llength [get_ports {sdram_clk~CLKOUT~218~70}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 18 [llength [get_ports {ddr_addr[2]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 19 [llength [get_ports {sdram_clk~CLKOUT~50~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 20 [llength [get_ports {ddr_addr[3]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 21 [llength [get_ports {sdram_clk~CLKOUT~218~25}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 22 [llength [get_ports {ddr_addr[4]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 23 [llength [get_ports {sdram_clk~CLKOUT~142~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 24 [llength [get_ports {ddr_addr[5]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 25 [llength [get_ports {sdram_clk~CLKOUT~218~59}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 26 [llength [get_ports {ddr_addr[6]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 27 [llength [get_ports {sdram_clk~CLKOUT~218~110}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 28 [llength [get_ports {ddr_addr[7]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 29 [llength [get_ports {sdram_clk~CLKOUT~218~26}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 30 [llength [get_ports {ddr_addr[8]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 31 [llength [get_ports {sdram_clk~CLKOUT~218~127}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 32 [llength [get_ports {ddr_addr[9]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 33 [llength [get_ports {sdram_clk~CLKOUT~218~138}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 34 [llength [get_ports {ddr_addr[10]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 35 [llength [get_ports {sdram_clk~CLKOUT~218~60}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 36 [llength [get_ports {ddr_addr[11]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 37 [llength [get_ports {sdram_clk~CLKOUT~218~35}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 38 [llength [get_ports {ddr_addr[12]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 39 [llength [get_ports {sdram_clk~CLKOUT~218~71}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 40 [llength [get_ports {ddr_addr[13]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 41 [llength [get_ports {sdram_clk~CLKOUT~74~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 42 [llength [get_ports {ddr_ba[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 43 [llength [get_ports {sdram_clk~CLKOUT~132~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 44 [llength [get_ports {ddr_ba[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 45 [llength [get_ports {sdram_clk~CLKOUT~218~126}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 46 [llength [get_ports {ddr_ba[2]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 47 [llength [get_ports {sdram_clk~CLKOUT~218~49}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 48 [llength [get_ports {ddr_cas_n}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 49 [llength [get_ports {sdram_clk~CLKOUT~218~149}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 50 [llength [get_ports {ddr_ck_lo ddr_ck_hi}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 51 [llength [get_ports {sdram_clk~CLKOUT~123~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 52 [llength [get_ports {ddr_cke[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 53 [llength [get_ports {sdram_clk~CLKOUT~95~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 54 [llength [get_ports {ddr_cs_n[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 55 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~131~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 56 [llength [get_ports {ddr_dm_lo[0] ddr_dm_hi[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 57 [llength [get_clocks {tx_cal_clk_90edge}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 58 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~83~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 59 [llength [get_ports {ddr_dm_lo[1] ddr_dm_hi[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 60 [llength [get_ports {sdram_clk~CLKOUT~73~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 61 [llength [get_ports {ddr_odt[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 62 [llength [get_ports {sdram_clk~CLKOUT~218~48}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 63 [llength [get_ports {ddr_ras_n}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 64 [llength [get_ports {sdram_clk~CLKOUT~218~94}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 65 [llength [get_ports {ddr_we_n}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 66 [llength [get_ports {rx_cal_clk~CLKOUT~148~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 67 [llength [get_ports {ddr_dq_in_lo[0] ddr_dq_in_hi[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 68 [llength [get_clocks {rx_cal_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 69 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~150~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 70 [llength [get_ports {ddr_dq_out_lo[0] ddr_dq_out_hi[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 71 [llength [get_ports {ddr_dq_oe[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 72 [llength [get_ports {rx_cal_clk~CLKOUT~157~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 73 [llength [get_ports {ddr_dq_in_lo[1] ddr_dq_in_hi[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 74 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~159~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 75 [llength [get_ports {ddr_dq_out_lo[1] ddr_dq_out_hi[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 76 [llength [get_ports {ddr_dq_oe[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 77 [llength [get_ports {rx_cal_clk~CLKOUT~164~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 78 [llength [get_ports {ddr_dq_in_lo[2] ddr_dq_in_hi[2]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 79 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~166~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 80 [llength [get_ports {ddr_dq_out_lo[2] ddr_dq_out_hi[2]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 81 [llength [get_ports {ddr_dq_oe[2]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 82 [llength [get_ports {rx_cal_clk~CLKOUT~149~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 83 [llength [get_ports {ddr_dq_in_lo[3] ddr_dq_in_hi[3]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 84 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~151~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 85 [llength [get_ports {ddr_dq_out_lo[3] ddr_dq_out_hi[3]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 86 [llength [get_ports {ddr_dq_oe[3]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 87 [llength [get_ports {rx_cal_clk~CLKOUT~189~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 88 [llength [get_ports {ddr_dq_in_lo[4] ddr_dq_in_hi[4]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 89 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~191~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 90 [llength [get_ports {ddr_dq_out_lo[4] ddr_dq_out_hi[4]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 91 [llength [get_ports {ddr_dq_oe[4]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 92 [llength [get_ports {rx_cal_clk~CLKOUT~156~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 93 [llength [get_ports {ddr_dq_in_lo[5] ddr_dq_in_hi[5]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 94 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~158~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 95 [llength [get_ports {ddr_dq_out_lo[5] ddr_dq_out_hi[5]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 96 [llength [get_ports {ddr_dq_oe[5]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 97 [llength [get_ports {rx_cal_clk~CLKOUT~165~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 98 [llength [get_ports {ddr_dq_in_lo[6] ddr_dq_in_hi[6]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 99 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~167~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 100 [llength [get_ports {ddr_dq_out_lo[6] ddr_dq_out_hi[6]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 101 [llength [get_ports {ddr_dq_oe[6]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 102 [llength [get_ports {rx_cal_clk~CLKOUT~188~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 103 [llength [get_ports {ddr_dq_in_lo[7] ddr_dq_in_hi[7]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 104 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~190~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 105 [llength [get_ports {ddr_dq_out_lo[7] ddr_dq_out_hi[7]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 106 [llength [get_ports {ddr_dq_oe[7]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 107 [llength [get_ports {rx_cal_clk~CLKOUT~82~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 108 [llength [get_ports {ddr_dq_in_lo[8] ddr_dq_in_hi[8]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 109 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~84~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 110 [llength [get_ports {ddr_dq_out_lo[8] ddr_dq_out_hi[8]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 111 [llength [get_ports {ddr_dq_oe[8]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 112 [llength [get_ports {rx_cal_clk~CLKOUT~39~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 113 [llength [get_ports {ddr_dq_in_lo[9] ddr_dq_in_hi[9]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 114 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~41~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 115 [llength [get_ports {ddr_dq_out_lo[9] ddr_dq_out_hi[9]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 116 [llength [get_ports {ddr_dq_oe[9]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 117 [llength [get_ports {rx_cal_clk~CLKOUT~22~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 118 [llength [get_ports {ddr_dq_in_lo[10] ddr_dq_in_hi[10]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 119 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~24~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 120 [llength [get_ports {ddr_dq_out_lo[10] ddr_dq_out_hi[10]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 121 [llength [get_ports {ddr_dq_oe[10]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 122 [llength [get_ports {rx_cal_clk~CLKOUT~92~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 123 [llength [get_ports {ddr_dq_in_lo[11] ddr_dq_in_hi[11]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 124 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~94~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 125 [llength [get_ports {ddr_dq_out_lo[11] ddr_dq_out_hi[11]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 126 [llength [get_ports {ddr_dq_oe[11]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 127 [llength [get_ports {rx_cal_clk~CLKOUT~23~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 128 [llength [get_ports {ddr_dq_in_lo[12] ddr_dq_in_hi[12]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 129 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~25~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 130 [llength [get_ports {ddr_dq_out_lo[12] ddr_dq_out_hi[12]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 131 [llength [get_ports {ddr_dq_oe[12]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 132 [llength [get_ports {rx_cal_clk~CLKOUT~38~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 133 [llength [get_ports {ddr_dq_in_lo[13] ddr_dq_in_hi[13]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 134 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~40~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 135 [llength [get_ports {ddr_dq_out_lo[13] ddr_dq_out_hi[13]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 136 [llength [get_ports {ddr_dq_oe[13]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 137 [llength [get_ports {rx_cal_clk~CLKOUT~11~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 138 [llength [get_ports {ddr_dq_in_lo[14] ddr_dq_in_hi[14]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 139 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~13~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 140 [llength [get_ports {ddr_dq_out_lo[14] ddr_dq_out_hi[14]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 141 [llength [get_ports {ddr_dq_oe[14]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 142 [llength [get_ports {rx_cal_clk~CLKOUT~12~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 143 [llength [get_ports {ddr_dq_in_lo[15] ddr_dq_in_hi[15]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 144 [llength [get_ports {tx_cal_clk_90edge~CLKOUT~14~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 145 [llength [get_ports {ddr_dq_out_lo[15] ddr_dq_out_hi[15]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 146 [llength [get_ports {ddr_dq_oe[15]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 147 [llength [get_ports {rx_cal_clk~CLKOUT~172~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 148 [llength [get_ports {ddr_dqs_in_lo[0] ddr_dqs_in_hi[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 149 [llength [get_ports {tx_cal_clk~CLKOUT~174~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 150 [llength [get_ports {ddr_dqs_out_lo[0] ddr_dqs_out_hi[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 151 [llength [get_clocks {tx_cal_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 152 [llength [get_ports {ddr_dqs_oe[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 153 [llength [get_ports {tx_cal_clk~CLKOUT~175~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 154 [llength [get_ports {ddr_dqs_oe_n[0]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 155 [llength [get_ports {rx_cal_clk~CLKOUT~30~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 156 [llength [get_ports {ddr_dqs_in_lo[1] ddr_dqs_in_hi[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 157 [llength [get_ports {tx_cal_clk~CLKOUT~32~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 158 [llength [get_ports {ddr_dqs_out_lo[1] ddr_dqs_out_hi[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 159 [llength [get_ports {ddr_dqs_oe[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 160 [llength [get_ports {tx_cal_clk~CLKOUT~33~1}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 161 [llength [get_ports {ddr_dqs_oe_n[1]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 162 [llength [get_ports {core_clk~CLKOUT~1~59}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 163 [llength [get_ports {system_spi_0_io_data_0_IN}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 164 [llength [get_clocks {core_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 165 [llength [get_ports {core_clk~CLKOUT~1~61}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 166 [llength [get_ports {system_spi_0_io_data_0_OUT}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 167 [llength [get_ports {system_spi_0_io_data_0_OE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 168 [llength [get_ports {core_clk~CLKOUT~1~60}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 169 [llength [get_ports {system_spi_0_io_data_1_IN}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 170 [llength [get_ports {core_clk~CLKOUT~1~62}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 171 [llength [get_ports {system_spi_0_io_data_1_OUT}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 172 [llength [get_ports {system_spi_0_io_data_1_OE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 173 [llength [get_ports {hdmi_tx_slow_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 174 [llength [get_clocks {hdmi_tx_slow_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 175 [llength [get_ports {hdmi_tx_fast_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 176 [llength [get_clocks {hdmi_tx_fast_clk}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 177 [llength [get_ports {hdmi_tx_slow_clk~CLKOUT~218~175}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 178 [llength [get_ports {tmds_clk_o[*]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 179 [llength [get_ports {tmds_clk_TX_OE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 180 [llength [get_ports {tmds_clk_TX_RST}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 181 [llength [get_ports {hdmi_tx_slow_clk~CLKOUT~218~215}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 182 [llength [get_ports {tmds_data0_o[*]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 183 [llength [get_ports {tmds_data0_TX_OE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 184 [llength [get_ports {tmds_data0_TX_RST}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 185 [llength [get_ports {hdmi_tx_slow_clk~CLKOUT~218~187}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 186 [llength [get_ports {tmds_data1_o[*]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 187 [llength [get_ports {tmds_data1_TX_OE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 188 [llength [get_ports {tmds_data1_TX_RST}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 189 [llength [get_ports {hdmi_tx_slow_clk~CLKOUT~218~200}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 190 [llength [get_ports {tmds_data2_o[*]}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 191 [llength [get_ports {tmds_data2_TX_OE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 192 [llength [get_ports {tmds_data2_TX_RST}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 193 [llength [get_ports {core_clk~CLKOUT~1~31}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 194 [llength [get_ports {system_spi_0_io_sclk_write}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 195 [llength [get_ports {core_clk~CLKOUT~1~30}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 196 [llength [get_ports {system_spi_0_io_ss}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 197 [llength [get_clocks {clk_25m}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 198 [llength [get_ports {jtag_inst1_RESET}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 199 [llength [get_ports {jtag_inst1_UPDATE}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a 200 [llength [get_ports {jtag_inst1_DRCK}]]"
puts "DPAD_SDC_COLLECTION_V1_0a438180868753d5e652ce3fe53097759b4b0d0899e428e3ae786b4a942d753a END"
create_clock -period 10.000 -name clk_100m [get_ports {clk_100m}]
