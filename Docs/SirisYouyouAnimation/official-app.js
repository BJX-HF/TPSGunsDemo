var pvTxt, PVswiper, musicList, wavesurfer, featureSwiper, teamSwiper, txtItems, musicPlayList, wallpaperDetialsSwiper;
//接口环境
var cmsData = {
	list: 'https://www.cbjq.com/api.php?op=search_api&action=get_article_list',
	detail: 'https://www.cbjq.com/api.php?op=search_api&action=get_article_detail',
	download: 'https://www.cbjq.com/api/config/tag/zt/index_download?filter=0',
	pre_download: 'https://www.cbjq.com/api/config/tag/zt/index_pre_download?filter=0',
	reserve: 'https://www.cbjq.com/api/config/tag/zt/appoint_config?filter=0',
	pc_download:'https://www.cbjq.com/cbjq/sendcode/get_pc_downlink_setting'
}

if (!(window.location.href.indexOf("local.xoyo.com") > -1 || window.location.href.indexOf("localhost") > -1 || window.location.href.indexOf("test-zt.xoyo.com") > -1)) {
	//极验正式环境
	var JY_api = {
		geturl: "py-api.cbjq.com/ws",
		pid: "9c6bc5c39b0dcd706938498aa0fb155c",
		geeTestSettings: {
			url: "//py-api.cbjq.com/ws/core/captcha/pre_auth", // TODO 生产环境需要更换
			requestImpl: (url, params) => {
				// 确保这里返回数据结构为: {code: xxx, data: {...}, msg: xxx, message: xxx}
				// 如果采用其他如 axios 等请自行 resolve 到以上数据结构层级
				return $.ajax({ url: url, data: params, dataType: 'jsonp' }).then(data => {
					return data;
				});
			}
		},
		pictureSettings: {
			captchaPicUrl: '//py-api.cbjq.com/ws/core/captcha/create'
		}
	}
} else {
	//极验测试环境
	var JY_api = {
		geturl: "test-ws.xoyo.com",
		pid: "572802db6e3b48ef9d8f657aa6dd8f72",
		codeLock: true,
		bookLock: true,
		geeTestSettings: {
			url: "//test-ws.xoyo.com/core/captcha/pre_auth", // TODO 生产环境需要更换
			requestImpl: (url, params) => {
				// 确保这里返回数据结构为: {code: xxx, data: {...}, msg: xxx, message: xxx}
				// 如果采用其他如 axios 等请自行 resolve 到以上数据结构层级
				return $.ajax({ url: url, data: params, dataType: 'jsonp' }).then(data => {
					return data;
				});
			}
		},
		pictureSettings: {
			captchaPicUrl: '//test-ws.xoyo.com/core/captcha/create'
		}
	}
}

var app = new Vue({
	el: '#App',
	data: {
		menuActiveIndex: 0,
		menu: [
			{ url: 'Gate', name: '零区大门' },
			// { url: 'Pre-Registration', name: '预约奖励' },
			{ url: 'Characters', name: '队员介绍' },
			{ url: 'Features', name: '游戏特色' },
			{ url: 'Moments', name: '光影记录' },
			{ url: 'News', name: '官方情报' }
		],
		commonInfo: {
			indexVideo: '',
			bilibili: '',
			weibo: '',
			qq: '',
			qq_title: '《尘白禁区》官方⑦群',
			qq_code: '',
			taptap: '',
		},
		company: '海南西山居互动娱乐科技有限公司',
		isShowFooterAdd: false,
		isReserveOpen: false,//是否下载预约
		reserveUrl: {
			taptap: '',
			appstore: ''
		},
		downloadCode: 'images/share/qqcode.png',
		isDownloadOpen: false,//是否开启下载
		downloadUrl: {
			pc: '',
			tap: '',
			appstore: '',
			andriod: ''
		},
		pcdowload_link:'',
		isPreDownloadOpen: false,//是否开启预下载
		preDownloadCode: 'images/share/qqcode.png',
		preDownloadUrl: {
			pc: '',
			tap: '',
			appstore: '',
			andriod: ''
		},
		ageDesc: false,
		adBan: [],
		adBanCur: '1',
		popUp: {
			booking: false,
			alertTips: false,
			infoShow: false,
			listShow: false,
			details: [],
			list: [],
			wallpaper: false,
			wallpaperInfo: false,
			featureDetails: false,
			pv: false,
			music: false,
			cartoon: false,
			cartoonInfo: false
		},
		booking: {
			status: false,
			codeLock: true,
			bookLock: true,
			selectId: 1,
			message: '提示语句',
			form: {
				phone: '',
				code: ''
			}
		},
		session_id: '',
		countdown: 60,
		page: {
			pagenum: 1,
			pagetotal: 0,
			pagesize: 8
		},
		allNews: [
			{
				category: '公告',
				list: []
			},
			{
				category: '活动',
				list: []
			},
			{
				category: '新闻',
				list: []
			},
		],
		allNewsHome: [
			{
				category: '公告',
				list: []
			},
			{
				category: '活动',
				list: []
			},
			{
				category: '新闻',
				list: []
			},
		],
		newsList: [],
		categoryNum: 0,
		listNewNews: [],
		listNews: {
			pagetotal: 0,
			category: '新闻',
			list: []
		},
		listNotice: {
			pagetotal: 0,
			list: []
		},
		listActivity: {
			pagetotal: 0,
			list: []
		},
		popUpCategoryNum: 0,
		feature: {
			list: []
		},
		rewardsList: [],
		bookingNumber: 0,
		teamList: [],
		teamMain: {},
		teamDescShow: 0,
		curAudioPlaying: [],
		moments: {
			wallpaper: [],
			pv: [],
			music: [],
			cartoon: {
				activeNum: '1',
				list: [],
				info: {
					name: '',
					img: ''
				}
			},
			wavemusic: {
				duration: '',
				currentTime: ''
			}
		},
		bigImage: '',
		catalog: {
			show: false,
			activeIndex: '1'
		},
		share: {
			url: window.location.href,
			title: '《尘白禁区》官方网站 - 轻科幻3D第三人称射击游戏',
			description: '《尘白禁区》是一款轻科幻题材的3D第三人称射击游戏。玩家将作为分析员加入海姆达尔部队，与其他成员一同对抗神秘的人形生物"泰坦"。在此过程中，人类社会在泰坦降临后产生的种种撕裂，以及被刻意隐藏的那些真相，都将被逐渐揭开……',
			images: 'images/share/share-icon.jpg'
		}
	},
	methods: {
		closeFooter() {
			mainswiper.slideTo(4, 1000, false);
			$("#App").removeClass("endFOOTshow");
		},
		openPopUp(name) {
			var _self = this;
			if (name == 'listShow') {
				_self.popUp.listShow = true;
				_self.changPopUpData(0);
				tracker.click_more();
			}
			if (name == 'wallpaper') {
				if (_self.moments.wallpaper.length == 0) {
					_self.getWallpaperList();//获取壁纸数据
					//壁纸
					var timer2 = setTimeout(function () {
						new Swiper(".wallpaperSwiper", {
							direction: "vertical",
							slidesPerView: "auto",
							freeMode: true,
							observer: true,
							scrollbar: {
								el: ".wallpaperSwiper .scrollbar",
								dragSize: 60,
							},
							mousewheel: true,
						});
						_self.wallpaperScript();
						clearTimeout(timer2)
					}, 1000)
				}
				_self.popUp.wallpaper = true;
				tracker.click_wallpaper();
				tracker.expose_page('壁纸', '');
			}
			if (name == 'wallpaperInfo') {
				_self.popUp.wallpaperInfo = true;
			}
			if (name == 'pv') {
				_self.popUp.pv = true;
				//PV
				_self.pvScript();
				tracker.click_pv();
				tracker.expose_page('PV', pvTxt.slides[PVswiper.realIndex].dataset.kinds)
			}
			if (name == 'music') {
				_self.popUp.music = true;
				//默认播放第一首音乐
				wavesurfer.play();
				tracker.click_music();
			}
			if (name == 'cartoon') {
				_self.popUp.cartoon = true;
				tracker.click_cartoon();
				//漫画
				_self.cartoonScript();
			}
			if (name == 'cartoonInfo') {
				_self.popUp.cartoonInfo = true;
			}
		},
		closepopUp(name) {
			var _self = this;
			if (name == 'infoShow') {
				_self.popUp.infoShow = false;
			}
			if (name == 'listShow') {
				_self.popUp.listShow = false;
				_self.popUpCategoryNum = 0;
				_self.page.pagenum = 1;
				_self.getNewsList();
				_self.getNoticeList();
				_self.getActivityList();
				tracker.click_exitinfo();
			}
			if (name == 'wallpaper') {
				_self.popUp.wallpaper = false;
				tracker.click_paper();
				new Swiper(".wallpaperSwiper").slideTo(0, 1000, false); //关闭时 返回顶部
			}
			if (name == 'wallpaperInfo') {
				tracker.click_exitpaper();
				_self.popUp.wallpaperInfo = false;
			}
			if (name == 'featureDetails') {
				_self.popUp.featureDetails = false;
			}
			if (name == 'pv') {
				_self.popUp.pv = false;
				var cptimer;
				if (cptimer) { clearTimeout(cptimer); }
				cptimer = setTimeout(() => {
					pvTxt.destroy(false);
					PVswiper.destroy(false);
				}, 500)
				tracker.click_pvback();
			}
			if (name == 'music') {
				_self.popUp.music = false;
				//关闭音乐
				wavesurfer.pause();
				wavesurfer.seekTo(0);
				musicPlayList.slideToLoop(0, 0, false)
				tracker.click_exitmusic();
			}
			if (name == 'cartoon') {
				_self.popUp.cartoon = false;
				tracker.click_exitcartoon1();
				var ctimer;
				if (ctimer) { clearTimeout(ctimer); }
				ctimer = setTimeout(() => {
					txtItems.slideTo(1, 1000, false);
					$("#flipster-0").click();
				}, 500)
			}
			if (name == 'cartoonInfo') {
				_self.popUp.cartoonInfo = false;
				tracker.click_exitcartoon2();
			}
		},
		openNews(id, catid, title, banid) {
			var _self = this;
			_self.popUp.infoData = [];
			if (banid != undefined) {
				catid = banid.slice(0, 4)
				id = banid.slice(-2)
			}

			window.open('news.html?catid=' + catid + '&infoid=' + id);

			//官方情报详情 上报
			if (title != undefined || title != '') {
				tracker.expose_page("官方情报", title)
			}
		},
		openVideoShow(m, trackerid, kinds) {
			var html = '<div class="popUp-videoShow">'
				+ '<div class="exit" onclick="videoClose()"><b>BACK</b></div>'
				+ '<div class="layer"></div>'
				+ '<div class="inner">'
				+ '<video autoplay controls src="' + m + '" controlslist="nodownload noremoteplayback">'
				+ '</video>'
				+ '</div>'
				+ '</div>'
			$('#App').append(html);
			setTimeout(() => {
				$(".popUp-videoShow").addClass("show");
			}, 100)
			//上报
			if (trackerid == 'home') {
				tracker.click_pagemovie();
			}
			if (trackerid == 'pv') {
				tracker.expose_page('PV', kinds);
			}
		},
		changData(num) {
			var _self = this
			$(".news-list").removeClass("show")
			_self.categoryNum = num
			setTimeout(() => {
				if (num == 0) {
					_self.newsList = _self.listNewNews
					tracker.click_new();
				}
				if (num == 1) {
					_self.newsList = _self.listNews.list
					tracker.click_news();
				}
				if (num == 2) {
					_self.newsList = _self.listNotice.list
					tracker.click_notice();
				}
				if (num == 3) {
					_self.newsList = _self.listActivity.list
					tracker.click_events();
				}
				setTimeout(() => {
					$(".news-list").addClass("show")
				}, 300)
			}, 300)
		},
		changPopUpData(num) {
			var _self = this;
			_self.popUp.list = [];
			_self.popUpCategoryNum = num
			if (num == 0) {
				_self.popUp.list = _self.listNewNews.slice(0, 8); //限制最新新闻个数
			} else {
				_self.page.pagenum = 1;
				_self.getNewsList();
				_self.getNoticeList();
				_self.getActivityList();
				if (num == 1) {
					_self.popUp.list = _self.listNews.list
					_self.page.pagetotal = _self.listNews.pagetotal
				}
				if (num == 2) {
					_self.popUp.list = _self.listNotice.list
					_self.page.pagetotal = _self.listNotice.pagetotal
				}
				if (num == 3) {
					_self.popUp.list = _self.listActivity.list
					_self.page.pagetotal = _self.listActivity.pagetotal
				}
			}

		},
		openBooking() {
			var _self = this;
			_self.popUp.booking = true;
			anime({
				targets: '#Booking',
				opacity: 1,
				scale: [1.5, 1],
				easing: 'linear',
				duration: 500
			});
			anime({
				targets: '#Booking .inner',
				opacity: [0, 1],
				translateX: [500, 0],
				duration: 500,
				easing: 'linear',
				delay: 100
			});

			anime({
				targets: '#Booking .tab',
				opacity: [0, 1],
				translateX: [100, 0],
				duration: 500,
				easing: 'linear',
				delay: 500
			});
			anime({
				targets: '#Booking .form dl:nth-child(1)',
				opacity: [0, 1],
				translateX: [100, 0],
				duration: 500,
				easing: 'linear',
				delay: 600
			});
			anime({
				targets: '#Booking .form dl:nth-child(2)',
				opacity: [0, 1],
				translateX: [100, 0],
				duration: 500,
				easing: 'linear',
				delay: 700
			});
			//首页立即预约 上报
			tracker.click_pagereserve();

		},
		closeBooking() {
			var _self = this;
			anime({
				targets: '#Booking .inner',
				opacity: 0,
				scale: [1, 0.8],
				easing: 'linear',
				duration: 500
			});
			anime({
				targets: '#Booking',
				opacity: 0,
				scale: [1, 1.5],
				easing: 'easeOutCubic',
				duration: 800,
				complete: function (anim) {
					if (anim.completed) {
						_self.popUp.booking = false;
						var animtimer;
						if (animtimer) { clearTimeout(animtimer); }
						animtimer = setTimeout(() => {
							$("#Booking,#Booking .inner,#Booking .tab,#Booking .form dl").removeAttr("style");
						}, 300)
					}
				}
			});
			_self.booking.status = false;
			_self.booking.form.phone = null;
			_self.booking.form.code = null;
			_self.countdown = 0;
			$(".popUp-Booking .form dd label").show()
		},
		//分页
		pageChange(pageindex) {
			var _self = this;
			if (pageindex < 1) {
				pageindex = 1;
			}
			if (pageindex > Math.ceil(_self.page.pagetotal / _self.page.pagesize)) {
				pageindex = Math.ceil(_self.page.pagetotal / _self.page.pagesize);
			}

			_self.page.pagenum = pageindex;
			if (_self.popUpCategoryNum == 1) {
				_self.getNewsList();
				var getntime = setTimeout(() => {
					_self.popUp.list = _self.listNews.list;
					clearTimeout(getntime);
				}, 300)
			} else if (_self.popUpCategoryNum == 2) {
				_self.getNoticeList();
				var getnotime = setTimeout(() => {
					_self.popUp.list = _self.listNotice.list;
					clearTimeout(getnotime);
				}, 300)
			} else if (_self.popUpCategoryNum == 3) {
				_self.getActivityList();
				var getatime = setTimeout(() => {
					_self.popUp.list = _self.listActivity.list;
					clearTimeout(getatime);
				}, 300)
			}
		},
		//千位
		formatThousand(num) {
			var reg = /\d{1,3}(?=(\d{3})+$)/g;
			return (num + '').replace(reg, '$&.');
		},
		//时间戳转换
		formatUpdate(num) {
			var date = new Date(num * 1000)
			var year = date.getFullYear().toString()
			var month = (date.getMonth() + 1).toString()
			var date = date.getDate().toString()
			if (month < 10) {
				month = '0' + month
			}
			if (date < 10) {
				date = '0' + date
			}
			return year + ' / ' + month + ' / ' + date
		},
		formatNewsDate(num) {
			var date = new Date(num * 1000)
			var year = date.getFullYear().toString()
			var month = (date.getMonth() + 1).toString()
			var date = date.getDate().toString()
			if (month < 10) {
				month = '0' + month
			}
			if (date < 10) {
				date = '0' + date
			}
			return year + month + date
		},
		formatMonth(num) {
			var date = new Date(num * 1000)
			var enName = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sept', 'Oct', 'Nov', 'Dec']
			return enName[(date.getMonth() + 1).toString() - 1]
		},
		formatFullYear(num) {
			var date = new Date(num * 1000)
			return date.getFullYear().toString()
		},
		formatDate(num) {
			var date = new Date(num * 1000)
			return date.getDate().toString()
		},
		formatTitle(title) {
			if (title != undefined) {
				return title.split('_').join('\n')
			}
		},
		selectPlatform(n) {
			this.booking.selectId = n
		},
		//延时操作
		setTime() {
			var _self = this;
			if (_self.countdown == 0) {
				$("#codebtn span").html('发送验证码');
				_self.countdown = 60;
				return false;
			} else {
				$("#codebtn span").html('重新发送倒计时:' + _self.countdown + 's');
				_self.countdown--;
			}
			setTimeout(function () {
				_self.setTime();
			}, 1000)
		},
		getAlertTips(t) {
			var _self = this
			_self.booking.message = t
			_self.popUp.alertTips = true;
			setTimeout(() => {
				_self.popUp.alertTips = false;
			}, 3000)
		},
		convertRange(n, t, o) {
			return (n - t[0]) * (o[1] - o[0]) / (t[1] - t[0]) + o[0]
		},
		mainScript() {
			var _self = this

			//新闻banner
			if (_self.adBan.length > 1) {
				new Swiper(".ad-banner .swiper-container", {
					effect: 'fade',
					fadeEffect: {
						crossFade: true,
					},
					speed: 1000,
					slideClass: 'pic',
					// loop: true,
					autoplay: {
						delay: 3000,
						disableOnInteraction: false
					},
					pagination: {
						el: '.pages-dots',
						bulletClass: 'ban-dot',
						bulletActiveClass: 'active',
						modifierClass: 'ban-dot-',
						clickable: true,
					},
					on: {
						transitionStart: function () {
							_self.adBanCur = this.realIndex + 1
						}
					}
				});
			}

			$(".news_link").click(function () {
				var id = $(this).data('id');
				var catid = $(this).data('catid');
				var articleid = $(this).data('articleid');
				//var title = $(this).data('title');
				_self.openNews(id, catid, '', articleid)
			});
			$(".video_link").click(function () {
				var link = $(this).data('link')
				_self.openVideoShow(link);
			});


			setTimeout(() => {
				_self.getNewNews();//最新情报
			}, 1000)

			//加载二级栏目数据
			_self.getPlayerList();//队员介绍
			_self.getGameFeature();//游戏特色
			//表单 placeholder 取消
			_self.cancelPlaceholder();

			//武器位置波浪
			_self.armsWave();
			var timer1 = setTimeout(function () {
				//队员
				_self.teamScript();
				_self.teamPicInit();
				//特色
				_self.featureScript();
				clearTimeout(timer1)
			}, 2000)


			//光影记录
			$(".moments-plate .items").hover(function () {
				$(this).siblings().addClass("black");
			}, function () {
				$(this).siblings().removeClass("black");
			});

			//复制
			var clipboard = new ClipboardJS('.g-copy');
			clipboard.on('success', function (e) {
				_self.getAlertTips('复制礼包码成功')
				e.clearSelection();
			});

		},
		cancelPlaceholder() {
			$(".form dd").each(function () {
				var tips = $(this).find("label");
				var input = $(this).find(".text");
				input.val("");
				input.focus(function () {
					tips.hide();
				});
				input.blur(function () {
					var val = $(this).val();
					if (val == "") tips.show();
				});
				tips.click(function () {
					$(this).hide();
					$(this).next(".text").focus();
				});
			});
		},
		CardScript(name) {
			var _self = this;
			var _card = $(name)
			_card.on("mousemove", function (e) {
				var _main = $(this)
				var n = e.clientX,
					t = e.clientY,
					o = _self.convertRange(n, [0, window.innerWidth], [-40, 40]),
					i = _self.convertRange(t, [0, window.innerHeight], [-40, 40]),
					a = _self.convertRange(t, [0, window.innerHeight], [8, -8]),
					r = _self.convertRange(n, [0, window.innerWidth], [-8, 8]);
				TweenMax.to(_main, 2, {
					x: o,
					y: i,
					rotationX: a,
					rotationY: r,
					overwrite: 5,
					ease: Expo.easeOut
				});
			});
			_card.on("mouseout", function (e) {
				var _main = $(this)
				TweenMax.to(_main, 2, {
					x: 0,
					y: 0,
					rotationX: 0,
					rotationY: 0,
					overwrite: 5,
					ease: Expo.easeOut
				});
			});
		},
		teamScript() {
			var _self = this;
			//队员
			teamSwiper = new Swiper(".teamSwiper", {
				effect: 'fade',
				observer: true,
				observeParents: true,
				updateOnWindowResize: true,
				fadeEffect: {
					crossFade: true,
				},
				speed: 1000,
				navigation: {
					prevEl: '.team-btnprev',
					nextEl: '.team-btnnext',
				},
				pagination: {
					el: '.team-page aside',
					bulletClass: 'ban-dot',
					bulletActiveClass: 'active',
					modifierClass: 'ban-dot-',
					clickable: true,
				},
				on: {
					slideChange: function () {
						if (mainswiper.activeIndex == 1) {
							tracker.expose_page('队员介绍', this.slides[this.activeIndex].dataset.kinds)
						}
					},
					transitionStart: function () {
						_self.teamDescShow = this.activeIndex;
						//切换内容
						$(".team-desc .main").removeClass("show");
						$("#teamPicSwiper").removeClass("active");
						var time2 = setTimeout(function () {
							_self.teamMain = _self.teamList[_self.teamDescShow];
							$(".team-desc .main").addClass("show");
							_self.imgLoad(_self.teamMain.role_image_1, function () {
								_self.imgLoad(_self.teamMain.role_image_2_shadow, function () {
									_self.teamPicInit();
									$("#teamPicSwiper").addClass("active");
								});
							});
							clearTimeout(time2);
						}, 500)

						var time3 = setTimeout(function () {
							var _arms = $(".team-desc .main").find(".arms")
							$("#arms-waves").css("top", _arms.position().top + _arms.outerHeight() / 2)
							clearTimeout(time3);
						}, 300)
						//分页焦点位置
						var nn = this.activeIndex + 1
						//if (nn >= 10) {
							$(".team-controls .cur").text(nn + " / ");
						// } else {
						// 	$(".team-controls .cur").text("0" + nn + " / ");
						// }
						if (nn > 5) {
							var numarr = (nn - 5) * - 0.32 + 'rem'
							$('.team-page aside').css("transform", "translateX(" + numarr + ")");
						} else {
							$('.team-page aside').css("transform", "translateX(0)");
						}
						if (nn <= 5) {
							$(".team-page .line").css("transform", "translateX(" + (nn - 1) * 0.32 + "rem)");
						} else {
							$(".team-page .line").css("transform", "translateX(" + 4 * 0.32 + "rem)");
						}
						//点击分页切换的时候 左右按钮的显示隐藏逻辑
						if (this.activeIndex == 0) {
							$(".team-btnprev,.team-btnnext_last").hide();
							$(".team-btnprev_last,.team-btnnext").show();
						}
						else if (this.activeIndex == _self.teamList.length - 1) {
							$(".team-btnprev,.team-btnnext_last").show();
							$(".team-btnprev_last,.team-btnnext").hide();
						} else {
							$(".team-btnprev,.team-btnnext").show();
							$(".team-btnprev_last,.team-btnnext_last").hide();
						}
					}
				}
			});


			var time4 = setTimeout(function () {
				if (_self.teamList.length >= 1) {
					var _arms = $(".team-desc .main").find(".arms")
					$("#arms-waves").css("top", _arms.position().top + _arms.outerHeight() / 2)
				}
				clearTimeout(time4);
			}, 300)

			if (teamSwiper.isBeginning) {
				$(".team-btnprev,.team-btnnext_last").hide();
				$(".team-btnprev_last,.team-btnnext").show();
			}
			//为了能循环的操作~_~
			$(".team-btnprev_last").click(function () {
				teamSwiper.slideTo((_self.teamList.length - 1), 1000, false)
				$(this).hide();
				$(".team-btnprev,.team-btnnext_last").show()
				$(".team-btnnext").hide();
			});
			$(".team-btnnext_last").click(function () {
				teamSwiper.slideTo(0, 1000, false)
				$(this).hide();
				$(".team-btnnext,.team-btnprev_last").show()
				$(".team-btnprev").hide();
			});

			$(".team-btnprev").click(function () {
				$(".team-btnnext").show();
				$(".team-btnnext_last").hide();
				if (teamSwiper.isBeginning) {
					$(".team-btnprev_last").show();
					$(this).hide();
				}
			});
			$(".team-btnnext").click(function () {
				$(".team-btnprev").show();
				$(".team-btnprev_last").hide()
				if (teamSwiper.isEnd) {
					$(".team-btnnext_last").show();
					$(this).hide();
				}
			});

		},
		teamPicInit() {
			var _self = this;
			$("#teamPicSwiper").empty();
			$("#teamPicSwiper").append('<div class="teamPicGroup-zc  swiper-container"><div class="swiper-wrapper"></div></div><div class="teamPicGroup-yz  swiper-container"><div class="swiper-wrapper"></div></div>');
			if (_self.teamMain.role_image_1) {
				$(".teamPicGroup-zc .swiper-wrapper").append('<div class="swiper-slide" data-kinds="' + _self.teamMain.title + '"><figure class="Ispic load-pic" style="background-image: url(' + _self.teamMain.role_image_1 + ');"></figure></div>')
			}
			if (_self.teamMain.role_image_2_shadow) {
				$(".teamPicGroup-yz .swiper-wrapper").append('<div class="swiper-slide"><figure class="Ispic load-pic" style="background-image: url(' + _self.teamMain.role_image_2_shadow + ');"></figure></div>')
			}
			if (_self.teamMain.role_image_1_shadow) {
				$(".teamPicGroup-yz .swiper-wrapper").append('<div class="swiper-slide"><figure class="Ispic load-pic" style="background-image: url(' + _self.teamMain.role_image_1_shadow + ');"></figure></div>')
			}
			if (_self.teamMain.role_image_2) {
				$(".teamPicGroup-zc .swiper-wrapper").append('<div class="swiper-slide" data-kinds="' + _self.teamMain.title_2 + '"><figure class="Ispic load-pic" style="background-image: url(' + _self.teamMain.role_image_2 + ');"></figure></div>')
				$(".teamPicGroup-zc").append('<div class="btn-area"><div class="btn-prev"></div><div class="btn-next"></div><aside class="ani"><span class="l"><i></i></span><em class="j"></em><em class="q"><i></i><i></i><i></i></em><span class="r"><i></i></span></aside></div>');
				_self.teamPicEach();
			} else {
				var etimer = setTimeout(() => {
					$(".team-desc .item-change").find(".item-c").eq(0).addClass('item-show').siblings().removeClass('item-show');
					$(".teamPicGroup-zc .swiper-slide").addClass("swiper-slide-active");
					clearTimeout(etimer)
				}, 300)
			}
			//清除播放中的样式
			$("#play-btn-a , #play-btn-b").removeClass("stop");
		},
		teamPicEach() {
			var _self = this;
			var yz = new Swiper('.teamPicGroup-zc', {
				effect: 'fade',
				observer: true,
				observeParents: true,
				updateOnWindowResize: true,
				fadeEffect: {
					crossFade: true,
				},
				speed: 1000,
				loop: true
			});
			var zc = new Swiper('.teamPicGroup-yz', {
				observer: true,
				observeParents: true,
				updateOnWindowResize: true,
				effect: 'fade',
				fadeEffect: {
					crossFade: true,
				},
				speed: 1000,
				loop: true,
				navigation: {
					prevEl: '.teamPicGroup-zc .btn-prev',
					nextEl: '.teamPicGroup-zc .btn-next',
				},
				controller: {
					control: yz
				},
				on: {
					transitionStart: function () {
						var e = this.realIndex
						$(".team-desc .item-change").find(".item-c").eq(e).addClass('item-show').siblings().removeClass('item-show');
						if ($("#play-btn-a").hasClass('stop')) {
							_self.pauseAudio('index-audio-a', 'play-btn-a', 'audio-currenttime-a')
						}
						if ($("#play-btn-b").hasClass('stop')) {
							_self.pauseAudio('index-audio-b', 'play-btn-b', 'audio-currenttime-b')
						}
						var atimer = setTimeout(() => {
							var _arms = $(".team-desc .main").find(".arms")
							$("#arms-waves").css("top", _arms.position().top + _arms.outerHeight() / 2)
							clearTimeout(atimer)
						}, 300)
					}
				}
			});
			//点击左右按钮上报
			$('.teamPicGroup-zc .btn-prev').click(function () {
				tracker.expose_page('队员介绍', yz.slides[yz.previousIndex - 1].dataset.kinds)
			});
			$('.teamPicGroup-zc .btn-next').click(function () {
				tracker.expose_page('队员介绍', yz.slides[yz.previousIndex - 1].dataset.kinds)
			});

			$(".teamPicGroup-zc .btn-area").hover(function () {
				$(".mouse").addClass("lighter");
			}, function () {
				$(".mouse").removeClass("lighter");
			});

		},
		//分享
		openShare(name) {
			var _self = this;
			var href = _self.share.url
			var TITLE = _self.share.title
			var SOURCE = ''
			var DESCRIPTION = _self.share.description
			var IMAGE = href + _self.share.images
			var SUMMARY = ''
			var qqurl = "http://connect.qq.com/widget/shareqq/index.html?url=" + href + "&title=" + TITLE + "&source=" + SOURCE + "&desc=" + DESCRIPTION + "&pics=" + IMAGE + "&summary=" + SUMMARY + "";
			var tiebaurl = "http://tieba.baidu.com/f/commit/share/openShareApi?url=" + href + "&title=" + TITLE + "&pic=" + IMAGE + "?pc_hash=REDpal"
			var qzoneurl = "http://sns.qzone.qq.com/cgi-bin/qzshare/cgi_qzshare_onekey?url=" + href + "&title=" + TITLE + "&desc=" + DESCRIPTION + "&summary=" + SUMMARY + "&site=" + SOURCE + "?pc_hash=DREDpal"
			var weibourl = "https://service.weibo.com/share/share.php?url=" + href + "&title=" + TITLE + "&pic=" + IMAGE + "&appkey={{WEIBOKEY}}"
			if (name == 'qq') {
				window.open(qqurl, "", "width=800,height=800");
				tracker.click_shareqq();
			}
			if (name == 'tieba') {
				window.open(tiebaurl, "", "width=800,height=800");
				tracker.click_sharetieba();
			}
			if (name == 'weibo') {
				window.open(weibourl, "", "width=800,height=800");
				tracker.click_shareweibo();
			}
			if (name == 'qzone') {
				window.open(qzoneurl, "", "width=800,height=800");
				tracker.click_shareqqspace();
			}
		},
		armsWave() {
			var h = $(window).height() * (74 / 929)
			var armswaves = new SineWaves({
				el: document.getElementById('arms-waves'),
				speed: 5,
				width: function () {
					return $(window).width() / 2.5;
				},
				height: function () {
					return h;
				},
				wavesWidth: '95%',
				ease: 'SineInOut',
				waves: [
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 110,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 115,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 120,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 125,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 130,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 135,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 140,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 145,
						segmentLength: 20
					},
					{
						timeModifier: 1,
						lineWidth: 1,
						amplitude: h * (35 / 74),
						wavelength: 150,
						segmentLength: 20
					}
				],
				resizeEvent: function () {
					var gradient = this.ctx.createLinearGradient(0, 0, this.width, 0);
					gradient.addColorStop(0, "rgba(48, 87, 218, 0)");
					gradient.addColorStop(0.5, "rgba(48, 87, 218, 0.36)");
					gradient.addColorStop(1, "rgba(48, 87, 218, 0)");

					var index = -1;
					var length = this.waves.length;
					while (++index < length) {
						this.waves[index].strokeStyle = gradient;
					}

					// Clean Up
					index = void 0;
					length = void 0;
					gradient = void 0;
				}
			});
		},
		musicBoxScript() {
			var _self = this;
			var h = $(window).height() * (36 / 929)
			wavesurfer = WaveSurfer.create({
				container: '#waveform-audio',
				waveColor: 'rgba(255,255,255,0.48)',
				progressColor: 'rgb(240,165,104)',
				height: h,
				barWidth: 1,
				barGap: 3
			});

			var Waves = new SineWaves({
				el: waves,
				speed: 4,
				width: function () {
					return 1;
				},
				height: function () {
					return progressMusic.clientHeight;
				},
				wavesWidth: '95%',
				ease: 'SineInOut',
				waves: [
					{
						timeModifier: 1,
						lineWidth: 2,
						amplitude: h * (28 / 36),
						wavelength: 50,
						segmentLength: 1,
						strokeStyle: '#3057da'
					},
				]
			});

			var elms = ['track', 'timer', 'duration', 'playPause', 'playBtn', 'pauseBtn', 'prevBtn', 'nextBtn', 'dot', 'progressMusic', 'cur', 'line'];

			elms.forEach(function (elm) {
				window[elm] = document.getElementById(elm);
			});

			musicPlayList = new Swiper('#playlist', {
				loop: true,
				speed: 300,
				eventsTarged: '#playlist',
				slideToClickedSlide: true,
				slidesPerView: 5,
				loopedSlides: 5,
				loopAdditionalSlides: 3,
				navigation: {
					nextEl: nextBtn,
					prevEl: prevBtn,
				},
				centeredSlides: true,
				mousewheel: true,
				watchSlidesProgress: true,
				observer: true,
				observeParents: true,
				on: {
					slideChange: function () {
						initWaveMusic(0);//恢复初始
						//console.log(this.realIndex);
						var sn=this.realIndex
						for (let index = 0; index < this.slides.length; index++) {
							const element = this.slides[index];
							if(element.dataset.swiperSlideIndex==sn){
								var s_link=element.dataset.link;
								var s_title=element.dataset.title;
								var s_img=element.dataset.img;
							}
						}
						$("#waveform-loading").show();
						wavesurfer.load(s_link);
						wavesurfer.on('ready', function () {
							$("#waveform-loading").hide();
							_self.moments.wavemusic.duration = wavesurfer.getDuration()
							duration.innerHTML = _self.formatTime(Math.round(_self.moments.wavemusic.duration));//当前总时长
						});
						track.innerHTML = s_title;//当前标题

						$("#musicFigure").addClass("leave");
						var pictime = setTimeout(() => {
							$("#musicFigure").css("background-image", "url(" + s_img + ")");//背景图
							_self.imgLoad(s_img, function () {
								$("#musicFigure").removeClass("leave");
							});
							clearTimeout(pictime)
						}, 500)

						$("#playlist .current").addClass("ani");
						var pctime = setTimeout(() => {
							$("#playlist .current").removeClass("ani");
							clearTimeout(pctime)
						}, 2400)
					}
				}
			});

			playPause.addEventListener('click', function () {
				wavesurfer.playPause();
			});
			//播放&暂停
			wavesurfer.on('play', function () {
				playBtn.style.display = 'none';
				pauseBtn.style.display = 'block';
				$("#waveform-loading").hide();
				tracker.expose_page('音乐', musicPlayList.slides[musicPlayList.realIndex].dataset.kinds)
			});
			wavesurfer.on('pause', function () {
				playBtn.style.display = 'block';
				pauseBtn.style.display = 'none';
			});
			//进度
			wavesurfer.on('audioprocess', function () {
				_self.moments.wavemusic.currentTime = wavesurfer.getCurrentTime();
				initWaveMusic(_self.moments.wavemusic.currentTime)
			});
			wavesurfer.on('seek', function () {
				_self.moments.wavemusic.currentTime = wavesurfer.getCurrentTime();
				initWaveMusic(_self.moments.wavemusic.currentTime)
			});

			//添加进度条可点击快进
			$(".music-box .progress-bar").click(function (e) {
				//console.log(e.clientX, e);
				var p = e.offsetX / $(this).width()
				wavesurfer.seekTo(p)
			});

			function initWaveMusic(c) {
				timer.innerHTML = _self.formatTime(Math.round(c));//当前进度时间
				var seekw = c / _self.moments.wavemusic.duration
				dot.style.left = seekw * 100 + '%'
				cur.style.left = seekw * 100 + '%'
				progressMusic.style.width = seekw * 100 + '%'
				//波浪更新
				var wavew = $(".wave").width() * seekw
				Waves.width = wavew
				Waves.waveWidth = wavew
				Waves.el.width = wavew
				Waves.el.style.width = wavew + 'px'
				Waves.el.style.marginTop = -progressMusic.clientHeight / 2 + 'px'
				var hp = Math.trunc(h * (28 / 36))
				var wa = Math.trunc(seekw * 100)
				var wal = Math.trunc(150 - seekw * 2 * 100)
				Waves.waves[0].amplitude = wa > hp ? wa = hp : wa
				Waves.waves[0].wavelength = wal < 50 ? wal = 50 : wal
				Waves.update()
				//end
			}

			//光点
			var path = anime.path('path#line1');
			var path2 = anime.path('path#line2');

			anime({
				targets: '.guang-1',
				translateX: path('x'),
				translateY: path('y'),
				rotate: path('angle'),
				duration: 5000,
				loop: true,
				direction: 'reverse',
				easing: 'linear',
			});

			anime({
				targets: '.guang-2',
				translateX: path2('x'),
				translateY: path2('y'),
				rotate: path2('angle'),
				direction: 'reverse',
				duration: 7000,
				loop: true,
				easing: 'linear'
			});

		},
		//转换时分
		formatTime(secs) {
			var minutes = Math.floor(secs / 60) || 0;
			var seconds = (secs - minutes * 60) || 0;

			return minutes + ':' + (seconds < 10 ? '0' : '') + seconds;
		},
		ageScript() {
			//适龄提示
			new Swiper(".age-tip-desc .info-main", {
				direction: "vertical",
				slidesPerView: "auto",
				freeMode: true,
				observer: true,
				scrollbar: {
					el: ".age-tip-desc .scrollbar",
					//draggable: true,
				},
				mousewheel: true,
			});
		},
		openAge() {
			var _self = this;
			_self.ageDesc = true;
			var timer = setTimeout(() => {
				_self.ageScript();
				clearTimeout(timer)
			}, 1000)
		},
		cartoonScript() {
			var _self = this;
			txtItems = new Swiper(".cartoonSwiper-txt .swiper-container", {
				effect: 'fade',
				fadeEffect: {
					crossFade: true,
				},
				on: {
					transitionStart: function () {
						_self.moments.cartoon.activeNum = this.activeIndex + 1
					}
				}
			});

			$(".flipster").flipster({
				style: 'carousel',
				enableNavButtons: true,
				enableMousewheel: true,
				start: 0,
				onItemSwitch: function () {
					var num = $(".flipster-carousel .flip-current").attr("data-flip-category");
					txtItems.slideTo(num, 1000, false);
				}
			});

			$(".flipster .pic").click(function () {
				var id = $(this).data("id")
					, tit = $(this).data("title")
					, img = $(this).data("img")
					, kinds = $(this).data("kinds");
				_self.openCartoonList(id, tit, img, kinds);
			});
		},
		cartoonInfoScript() {
			//漫画详情
			new Swiper(".cartoonInfoSwiper", {
				direction: "vertical",
				slidesPerView: "auto",
				freeMode: true,
				observer: true,
				scrollbar: {
					el: ".scrollbar1",
					//draggable: true,
				},
				mousewheel: true,
			});
		},
		cartoonListScript() {
			//漫画目录
			new Swiper(".cartoonListSwiper", {
				direction: "vertical",
				slidesPerView: "auto",
				freeMode: true,
				observer: true,
				observeParents: true,
				scrollbar: {
					el: ".cartoonListSwiper .scrollbar2",
					//draggable: true,
				},
				mousewheel: true,
			});
		},
		openFullImage(name, index) {
			tracker.expose_page('壁纸', name);
			wallpaperDetialsSwiper.slideToLoop(index, 0, false);
			this.openPopUp('wallpaperInfo');
		},
		//壁纸切换效果
		wallpaperScript() {
			wallpaperDetialsSwiper = new Swiper('.wallpaperDetialsSwiper', {
				speed: 1000,
				loop: true,
				navigation: {
					nextEl: '.popUp-wallpaperInfo .arrow .next',
					prevEl: '.popUp-wallpaperInfo .arrow .prev',
				}
			});
		},
		//判断图加载完
		imgLoad(img, callback) {
			var pic = new Image
			pic.src = img
			var timer = setInterval(function () {
				if (pic.complete) {
					callback(pic)
					clearInterval(timer)
				}
			}, 50)
		},
		openCartoonList(id, tit, img, kinds) {
			var _self = this;
			_self.openPopUp('cartoonInfo');
			_self.moments.cartoon.info.name = tit;
			_self.moments.cartoon.info.img = img;
			_self.catalog.activeIndex = id;
			_self.imgLoad(img, function () {
				_self.cartoonInfoScript();
			})
			_self.btnDisabled();//按钮置灰
			tracker.expose_page('漫画', kinds);
		},
		openCatalog() {
			this.catalog.show = !this.catalog.show;
		},
		changeCatalog(id, tit, img, kinds) {
			var _self = this;
			_self.moments.cartoon.info.name = tit;
			_self.moments.cartoon.info.img = img;
			_self.catalog.activeIndex = id;
			_self.imgLoad(img, function () {
				_self.cartoonInfoScript();
			});
			this.btnDisabled();//按钮置灰

			tracker.expose_page('漫画', kinds);
		},
		catalogPageBtn(e) {
			var _this = $(".popUp-cartoonInfo .list dd.active aside").parent("dd")
			if (e == 'prev') {
				_this.prev().find("aside").click();
			}
			if (e == 'next') {
				_this.next().find("aside").click();
			}
			this.btnDisabled();//按钮置灰
		},
		btnDisabled() {
			var dd = '.popUp-cartoonInfo .list dd.active'
			var btna = '.popUp-cartoonInfo .change-btn a'
			var btntimer;
			if (btntimer) { clearTimeout(btntimer); }
			btntimer = setTimeout(function () {
				if ($(dd).prev("dd").length == 0) {
					$(btna).eq(0).addClass("disabled");
					$(btna).eq(0).attr("data-cursor", 'none');
				} else {
					$(btna).eq(0).removeClass("disabled");
					$(btna).eq(0).attr("data-cursor", 'change');
				}
				if ($(dd).next("dd").length == 0) {
					$(btna).eq(1).addClass("disabled");
					$(btna).eq(1).attr("data-cursor", 'none');
				} else {
					$(btna).eq(1).removeClass("disabled");
					$(btna).eq(1).attr("data-cursor", 'change');
				}

				$(".popUp-cartoonInfo .change-btn a[data-cursor='none']").hover(function () {
					$(".mouse").removeClass("lighter");
				});
				$(".popUp-cartoonInfo .change-btn a[data-cursor='change']").hover(function () {
					$(".mouse").addClass("lighter");
				}, function () {
					$(".mouse").removeClass("lighter");
				});
			}, 500)
		},
		//游戏特色滚动效果
		featureScript() {
			var _self = this;
			featureSwiper = new Swiper('#FEATURES .swiper-container', {
				loop: true,
				speed: 1000,
				observer: true,
				slidesPerView: 4,
				centeredSlides: true,
				watchSlidesProgress: true,
				autoplay: {
					delay: 4000,
					disableOnInteraction: false,
				},
				navigation: {
					prevEl: '.feature-btn .prev',
					nextEl: '.feature-btn .next',
				},
				pagination: {
					el: '.feature-page aside',
					bulletClass: 'ban-dot',
					bulletActiveClass: 'active',
					modifierClass: 'ban-dot-',
					clickable: true,
				},
				on: {
					transitionStart: function () {
						var nn = this.realIndex + 1
						$(".feature-controls .cur").text(nn);
						if (nn > 5) {
							var numarr = (nn - 5) * - 0.32 + 'rem'
							$('.feature-page aside').css("transform", "translateX(" + numarr + ")");
						} else {
							$('.feature-page aside').css("transform", "translateX(0)");
						}
						if (nn <= 5) {
							$(".feature-page .line").css("transform", "translateX(" + (nn - 1) * 0.32 + "rem)");
						} else {
							$(".feature-page .line").css("transform", "translateX(" + 4 * 0.32 + "rem)");
						}

					}
				}
			});
			if (mainswiper.activeIndex != 2) {
				featureSwiper.autoplay.stop();
			}

			//点击左右按钮上报
			$(".feature-btn a").click(function () {
				var num = featureSwiper.realIndex
				var kinds = featureSwiper.slides[num].dataset.kinds
				tracker.expose_page('游戏特色', kinds);
			});

			//大图
			var featureDetailsSwiper = new Swiper('.featureDetailsSwiper', {
				speed: 1000,
				loop: true,
				observer: true,
				watchSlidesProgress: true,
				navigation: {
					nextEl: '.popUp-featureDetails .arrow .next',
					prevEl: '.popUp-featureDetails .arrow .prev',
				},
			});
			//点击显示大图
			$("#FEATURES .swiper-slide .pic").click(function () {
				var n = $(this).parent(".swiper-slide").data("swiper-slide-index");
				_self.popUp.featureDetails = true;
				featureDetailsSwiper.slideToLoop(n, 0, false);
			});

		},
		//PV效果
		pvScript() {
			var _self = this;
			pvTxt = new Swiper('#pv-txt', {
				speed: 1000,
				effect: 'fade',
				fadeEffect: {
					crossFade: true,
				}
			});

			var PV = '#pv-pic'
			PVswiper = new Swiper(PV, {
				loop: true,
				speed: 300,
				eventsTarged: '#pv-pic',
				slideToClickedSlide: true,
				direction: "vertical",
				slidesPerView: 5,
				loopedSlides: 5,
				loopAdditionalSlides: 2,
				autoplay: {
					delay: 5000,
					disableOnInteraction: false
				},
				centeredSlides: true,
				mousewheel: true,
				watchSlidesProgress: true,
				observer: true,
				observeParents: true,
				on: {
					transitionStart: function () {
						$("#pv-pic  .swiper-slide .pic").unbind('click');
					},
					transitionEnd: function () {
						$("#pv-pic  .swiper-slide-prev").prev(".swiper-slide").find(".pic").click(function () {
							PVswiper.slidePrev(0);
							PVswiper.slidePrev();
							tracker.expose_page('PV', pvTxt.slides[PVswiper.realIndex].dataset.kinds)
						});
						$("#pv-pic  .swiper-slide-prev .pic").click(function () {
							PVswiper.slidePrev();
							tracker.expose_page('PV', pvTxt.slides[PVswiper.realIndex].dataset.kinds)
						});
						$("#pv-pic  .swiper-slide-next .pic").click(function () {
							PVswiper.slideNext();
							tracker.expose_page('PV', pvTxt.slides[PVswiper.realIndex].dataset.kinds)
						});
						$("#pv-pic  .swiper-slide-next + .swiper-slide .pic").click(function () {
							PVswiper.slideNext(0);
							PVswiper.slideNext();
							tracker.expose_page('PV', pvTxt.slides[PVswiper.realIndex].dataset.kinds)
						});
					},
					slideChange: function () {
						pvTxt.slideTo(this.realIndex, 1000, false)
					}
				},
			});

			$("#pv-pic .open-video").hover(function () {
				$(".mouse").addClass("lighter");
			}, function () {
				$(".mouse").removeClass("lighter");
			});

			$("#pv-pic .open-video").click(function () {
				var link = $(this).data("link")
				var kinds = $(this).data("kinds")
				_self.openVideoShow(link, 'pv', kinds)
			});
		},
		playAudio(id, kinds, btn, time) {
			//console.log(id);
			var _self = this
			var music = document.getElementById(id);
			var but = document.getElementById(btn);
			var tim = document.getElementById(time);
			music.play();
			but.className = 'btn stop'
			music.addEventListener("timeupdate", function () {
				tim.innerHTML = _self.formatTime(Math.round(music.currentTime))
			});
			music.addEventListener("ended", function () {
				but.className = 'btn'
			});
			_self.curAudioPlaying = [id, btn] //记录当前播放的视频ID 以便切换是暂停音频
			tracker.click_audio(kinds);
		},
		pauseAudio(id, btn, time) {
			var music = document.getElementById(id);
			var but = document.getElementById(btn);
			music.pause();
			music.currentTime = '0'
			but.className = 'btn'
		},
		//--------获取数据-------------//
		//获取全局变量
		getVariable() {
			var _self = this;
			var url = 'https://' + JY_api.geturl + '/p/' + JY_api.pid + '/phone_subscribe/get_config';
			axios.post(url).then(function (response) {  //处理后台返回的数据。
				var data = response.data;
				if (data.status == 1) {
					data = data.data;
					_self.session_id = data.session_id;
				}
			}).catch(function (error) {  //发生错误时的处理
				console.log(error);
			});
		},
		GetUrlParam(name) {
			return decodeURIComponent((new RegExp('[?|&]' + name + '=' + '([^&;]+?)(&|#|;|$)').exec(location.href) || [, ""])[1].replace(/\+/g, '%20')) || null
		},
		//获取手机号验证码
		getPhoneCode() {
			var _self = this;
			if (!_self.booking.codeLock) {
				return;
			}
			_self.booking.codeLock = false;
			var _self = this;
			_self.booking.form.phone = $("#phoneNumber").val();
			var reg = /^1[3-9]\d{9}$/;
			if (_self.booking.form.phone == '') {
				_self.booking.codeLock = true;
				_self.getAlertTips("请输入手机号码");
				return;
			}
			if (!reg.test(_self.booking.form.phone)) {
				_self.booking.codeLock = true;
				_self.getAlertTips("请输入正确的手机号码");
				return;
			}
			var html = $("#codebtn span").html();
			if (html == '发送验证码') {
				// 业务代码
				var CaptchaHandler = window.CaptchaHandler['default'];
				var captchaHandler = new CaptchaHandler({ geeTestSettings: JY_api.geeTestSettings, pictureSettings: JY_api.pictureSettings });
				captchaHandler.verify().then(function (response) {
					/**
					 * 极验验证成功后弹出结果
					 */
					if (response.state == 1) {
						response = response.data;
						var url = 'https://' + JY_api.geturl + '/p/' + JY_api.pid + '/phone_subscribe/get_phone_code';
						var postdata = {
							"phone": _self.booking.form.phone,
						}
						for (var prop in response) {
							if (response.hasOwnProperty(prop)) {
								postdata[prop] = response[prop];
							}
						}
						// 请求需要带cookie去请求后端
						axios({ method: 'post', url, data: postdata, withCredentials: true }).then(function (response) {
							var data = response.data;
							if (data.code == 1) {
								data = data.data;
								_self.booking.codeLock = true;
								_self.setTime();
							} else {
								_self.booking.codeLock = true;
								_self.getAlertTips(data.message);
							}
						}).catch(function (error) {
							console.log(error);
						});
					} else {
						_self.booking.codeLock = true;
					}
					captchaHandler.reset();
				});
			}
		},
		//立即预约
		BookNow() {
			var _self = this;
			if (!_self.booking.bookLock) {
				return;
			}
			_self.booking.bookLock = false;
			_self.booking.form.phone = $("#phoneNumber").val();
			_self.booking.form.code = $("#phoneCode").val();
			var reg = /^1[3-9]\d{9}$/;
			if (_self.booking.form.phone == '') {
				_self.booking.bookLock = true;
				_self.getAlertTips("请输入手机号码");
				return;
			}
			if (!reg.test(_self.booking.form.phone)) {
				_self.booking.bookLock = true;
				_self.getAlertTips("请输入正确的手机号码");
				return;
			}
			if (_self.booking.form.code == '') {
				_self.booking.bookLock = true;
				_self.getAlertTips("请输入验证码");
				return;
			}
			var ext1 = "";
			if (_self.booking.selectId == 1) {
				ext1 = "iOS";
			} else if (_self.booking.selectId == 2) {
				ext1 = "安卓";
			} else if (_self.booking.selectId == 3) {
				ext1 = "PC";
			} else {
				_self.booking.bookLock = true;
				_self.getAlertTips("请选择预约平台");
				return;
			}
			var ext2 = _self.GetUrlParam("utm_source");
			var url = 'https://' + JY_api.geturl + '/p/' + JY_api.pid + '/phone_subscribe/subscribe?phone=' + _self.booking.form.phone + '&code=' + _self.booking.form.code + '&ext1=' + ext1 + '&ext2=' + ext2;
			axios.post(url).then(function (response) {
				var data = response.data;
				if (data.status == 1) {
					_self.booking.status = true;
					_self.booking.bookLock = true;
					//弹窗立即预约 成功 上报
					tracker.click_windowreserve(_self.booking.form.phone, 'success', '');
					//sem埋点上报(上线开启)
					// function S4() { 
					//     return (((1+Math.random())*0x10000)|0).toString(16).substring(1); 
					// };
					// function guid() { 
					//     return (S4()+S4()+"-"+S4()+"-"+S4()+"-"+S4()+"-"+S4()+S4()+S4()); 
					//  };
					//  var DID_cookie= JSON.parse(localStorage.getItem('sem_deviceId'))
					//  if(DID_cookie == null) {
					//      var DID=guid()
					//      localStorage.setItem('sem_deviceId',JSON.stringify(DID))
					//      semReport({eventId:'btForm', deviceId: DID});
					//  }else{
					//     semReport({eventId:'btForm', deviceId: DID_cookie});
					//  }
					//用户成功预约后上报所选预约平台
					if (ext1 == 'iOS') {
						tracker.click_selectios()
					} else if (ext1 == '安卓') {
						tracker.click_selectandroid()
					} else if (ext1 == 'PC') {
						tracker.click_selectpc()
					}
					_self.booking.form.phone = null;
					_self.booking.form.code = null;
				} else {
					//弹窗立即预约 失败 上报
					_self.booking.bookLock = true;
					tracker.click_windowreserve(_self.booking.form.phone, 'fail', data.message)
					_self.getAlertTips(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//首屏视频
		getHomeVideo() {
			var _self = this;
			var url = cmsData.list + '&catid=7116&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.commonInfo = {
						indexVideo: data.list[0].index_pv_link,
						bilibili: data.list[0].link_bilibili,
						weibo: data.list[0].link_weibo,
						qq: data.list[0].link_qq,
						qq_title: data.list[0].qrcode_title,
						qq_code: data.list[0].qrcode_img,
						taptap: data.list[0].link_taptap,
					}

				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		getQueryString(name) {
			var reg = new RegExp("(^|&)" + name + "=([^&]*)(&|$)", "i");
			var r = window.location.search.substr(1).match(reg);
			if (r != null) {
				return unescape(r[2]);
			};
			return null;
		},
		//获取下载配置
		getDownload() {
			var _self = this;
			var url = cmsData.download;
			axios.post(url).then(function (response) {  //处理后台返回的数据。
				var data = response.data;
				_self.downloadUrl = {
					tap: data.taptap_download_link,
					appstore: data.ios_download_link,
					//andriod: data.adr_download_link
				}

				//需要改变安卓包的地址
				var downloadLink =data.adr_download_link;

				var  qudao=[
					{name:'bdsem',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_bdsem.bdsem1_30227.mtp.apk'},
					{name:'bdsem1',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_bdsem.bdsem1_30227.mtp.apk'},
					{name:'sgsem',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_sgsem_30020.mtp.apk'},
					{name:'sgsem1',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_sgsem1_30020.mtp.apk'},
					{name:'smsem',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_smsem_30020.mtp.apk'},
					{name:'smsem1',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_smsem1_30020.mtp.apk'},
					{name:'bisem',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_bisem_30020.mtp.apk'},
					{name:'bisem1',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_bisem1_30020.mtp.apk'},
					{name:'360sem',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_360sem_30020.mtp.apk'},
					{name:'360sem1',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_360sem1_30020.mtp.apk'},
					{name:'mnbk1',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_mnbk1_30020.mtp.apk'},
					{name:'douyu',link:'https://cbjq-content.xoyocdn.com/ob202307/setup/ob202307/setup/Android/CBJQ_douyu_30020.mtp.apk'}
				]
				
				// 获取utm_source参数
				var utm_source = _self.getQueryString("utm_source");
				if (utm_source != "" && utm_source != null) {
					    // 遍历渠道数组，查找匹配的渠道
						for (var i = 0; i < qudao.length; i++) {
							if (qudao[i].name === utm_source) {
								// 找到匹配的渠道，使用对应的下载链接
								downloadLink = qudao[i].link;
								//console.log('找到匹配渠道：' + utm_source + '，使用链接：' + downloadLink);
								break;
							}
						}
				}
				
				_self.downloadUrl.andriod = downloadLink;

				// var utm_source = _self.getQueryString("utm_source");
				// if (utm_source != "" && utm_source != null) {
				// 	var android_channels = data.android_channels;
					
				// 	if (android_channels != "") {
				// 		var snsArr = android_channels.split(/[(\r\n)\r\n]+/);
				// 		snsArr.forEach((item, index) => {
				// 			if (!item) {
				// 				snsArr.splice(index, 1);
				// 			}
				// 			var channels = item.split('|');
				// 			if (channels.length > 1) {
				// 				if (channels[0] == utm_source) {
				// 					_self.downloadUrl.andriod = channels[1]
				// 				}
				// 			}

				// 		})
				// 	}
				// }
				if (data.download_state == "1") {
					_self.isDownloadOpen = true;
				} else {
					_self.isDownloadOpen = false;
				}
			}).catch(function (error) {  //发生错误时的处理
				console.log(error);
			});
		},
		// 获取pc下载链接
		getPcDownload(){
			var _self = this;
			var url = 'https://' + JY_api.geturl + '/cbjq/sendcode/get_pc_downlink_setting';
			axios.post(url).then(function (response) {
				var data = response.data;
			
				var downloadLink = data.data.link;
				
				// 获取utm_source参数
				var utm_source = _self.getQueryString("utm_source");
				if (utm_source != "" && utm_source != null) {
					// 定义允许的utm_source值
					var allowedUtmSources = ['bdsem', 'sgsem', 'smsem', 'bisem', '360sem','bdsem1', 'sgsem1', 'smsem1', 'bisem1', '360sem1','mnbk1','douyu'];
					
					if (allowedUtmSources.includes(utm_source)) {
						// 检查链接是否以.exe结尾
						if (downloadLink.endsWith('.exe')) {
							// 在.exe前插入-AT=utm_source（用于统计追踪）
							downloadLink = downloadLink.replace('.exe', '-AT=' + utm_source + '.exe');
						}
					}
				}
				
				_self.pcdowload_link = downloadLink;
				
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取预下载配置
		getPreDownload() {
			var _self = this;
			var url = cmsData.pre_download;
			axios.post(url).then(function (response) {  //处理后台返回的数据。
				var data = response.data;
				_self.preDownloadUrl = {
					pc: data.pc_download_link,
					tap: data.taptap_download_link,
					appstore: data.ios_donwload_link,
					andriod: data.adr_download_link
				}
				var utm_source = _self.getQueryString("utm_source");
				if (utm_source != "" && utm_source != null) {
					var android_channels = data.android_channels;
					if (android_channels != "") {
						var snsArr = android_channels.split(/[(\r\n)\r\n]+/);
						snsArr.forEach((item, index) => {
							if (!item) {
								snsArr.splice(index, 1);
							}
							var channels = item.split('|');
							if (channels.length > 1) {
								if (channels[0] == utm_source) {
									_self.preDownloadUrl.andriod = channels[1]
								}
							}

						})
					}
				}
				if (data.download_state == "1") {
					_self.isPreDownloadOpen = true;
				} else {
					_self.isPreDownloadOpen = false;
				}
			}).catch(function (error) {  //发生错误时的处理
				console.log(error);
			});
		},
		//获取预约配置
		getReserve() {
			var _self = this;
			var url = cmsData.reserve;
			axios.post(url).then(function (response) {  //处理后台返回的数据。
				var data = response.data;
				if (data.appoint_show == "1") {
					_self.isReserveOpen = true;
					_self.reserveUrl = {
						taptap: data.link_taptap,
						appstore: data.link_appstore
					}
				} else {
					_self.isReserveOpen = false;
				}
			}).catch(function (error) {  //发生错误时的处理
				console.log(error);
			});
		},
		//新闻banner
		getAdBan() {
			var _self = this;
			var url = cmsData.list + '&catid=7117&page=1&num=4&order_by=inputtime&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.adBan = data.list;
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取公告
		getNoticeList() {
			var _self = this;
			var url = cmsData.list + '&catid=7130&page=' + _self.page.pagenum + '&num=' + _self.page.pagesize + '&order_by=inputtime';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.allNews[0].list = data.list.slice(0, 8)//最新列表内页抽8条
					_self.allNewsHome[0].list = data.list.slice(0, 5)//最新列表首页抽5条
					_self.listNotice.list = data.list
					_self.listNotice.pagetotal = data.total
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取活动
		getActivityList() {
			var _self = this;
			var url = cmsData.list + '&catid=7131&page=' + _self.page.pagenum + '&num=' + _self.page.pagesize + '&order_by=inputtime';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.allNews[1].list = data.list.slice(0, 8)//最新列表内页抽8条
					_self.allNewsHome[1].list = data.list.slice(0, 5)//最新列表首页抽5条
					_self.listActivity.list = data.list
					_self.listActivity.pagetotal = data.total
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取新闻
		getNewsList() {
			var _self = this;
			var url = cmsData.list + '&catid=7132&page=' + _self.page.pagenum + '&num=' + _self.page.pagesize + '&order_by=inputtime';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.allNews[2].list = data.list.slice(0, 8);//最新列表内页抽8条
					_self.allNewsHome[2].list = data.list.slice(0, 5)//最新列表首页抽5条
					_self.listNews.list = data.list
					_self.listNews.pagetotal = data.total
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取(新闻,公告,活动)最新
		getNewNews() {
			var _self = this;
			_self.allNews.forEach(element => {
				element.list.forEach(elm => {
					var map = { category: element.category };
					var newdata = Object.assign(map, elm)
					_self.listNewNews.push(newdata)
					_self.popUp.list.push(newdata)
				});
			});

			_self.allNewsHome.forEach(element => {
				element.list.forEach(elm => {
					var map = { category: element.category };
					var newdata = Object.assign(map, elm)
					_self.newsList.push(newdata)
				});
			});

			_self.listNewNews.sort((a, b) => b.inputtime - a.inputtime);
			_self.newsList.sort((a, b) => b.inputtime - a.inputtime);
			_self.popUp.list.sort((a, b) => b.inputtime - a.inputtime);
		},
		//获取游戏特色
		getGameFeature() {
			var _self = this;
			var url = cmsData.list + '&catid=7123&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.feature.list = data.list;
					if (mainswiper.activeIndex == 2) {
						tracker.expose_page('游戏特色', _self.feature.list[0].title);
					}
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取预约人数
		getBookNumber() {
			var _self = this;
			var url = 'https://' + JY_api.geturl + '/p/' + JY_api.pid + '/phone_subscribe/get_total';
			axios.post(url).then(function (response) {  //处理后台返回的数据。
				var data = response.data;
				if (data.status == 1) {
					data = data.data;
					_self.bookingNumber = data.total;
				}
			}).catch(function (error) {  //发生错误时的处理
				console.log(error);
			});
		},
		//获取预约奖励
		getRewardsList() {
			var _self = this;
			var url = cmsData.list + '&catid=7125&page=1&num=4&order_by=inputtime&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data.list[0];
					_self.rewardsList = [{
						count: data.step_one_count,
						image: data.step_one_image,
						number: data.step_one_number,
						name: data.step_one_award
					}, {
						count: data.step_two_count,
						image: data.step_two_image,
						number: data.step_two_number,
						name: data.step_two_award
					}, {
						count: data.step_three_count,
						image: data.step_three_image,
						number: data.step_three_number,
						name: data.step_three_award
					}, {
						count: data.step_four_count,
						image: data.step_four_image,
						number: data.step_four_number,
						name: data.step_four_award
					}, {
						count: data.step_five_count,
						image: data.step_five_image,
						number: data.step_five_number,
						name: data.step_five_award
					}, {
						count: data.step_six_count,
						image: data.step_six_image,
						number: data.step_six_number,
						name: data.step_six_award
					}];
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取队员介绍
		getPlayerList() {
			var _self = this;
			var url = cmsData.list + '&catid=7124&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.teamList = data.list;
					_self.teamMain = _self.teamList[0]
					if (mainswiper.activeIndex == 1) {
						tracker.expose_page('队员介绍', _self.teamList[0].title);
					}
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取壁纸列表
		getWallpaperList() {
			var _self = this;
			var url = cmsData.list + '&catid=7121' + '&num=99';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.moments.wallpaper = data.list;
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取漫画列表
		getCartoonList() {
			var _self = this;
			var url = cmsData.list + '&catid=7120&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data;
					_self.moments.cartoon.list = data.list;
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取PV
		getPVList() {
			var _self = this;
			var url = cmsData.list + '&catid=7119&moreinfo=1';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data.list;
					_self.moments.pv = data;
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		//获取音乐
		getMusic() {
			var _self = this;
			var url = cmsData.list + '&catid=7122';
			axios.get(url).then(function (response) {
				var data = response.data;
				if (data.code == 1) {
					data = data.data.list;
					_self.moments.music = data
				} else {
					console.log(data.message);
				}
			}).catch(function (error) {
				console.log(error);
			});
		},
		getCompany() {
			var _self = this;
			var url = window.location.href
			var name = _self.GetUrlParam("utm_source");
			//if (/2023/i.test(url)) {
			if (name == 'sem' || name == 'pz') {
				_self.company = '成都西山居世游科技有限公司';
				_self.isShowFooterAdd = true;
			}
			//}
		},
	},
	mounted() {
		var _self = this;
		// _self.getVariable();//全局变量
		// _self.getBookNumber();//预约人数
		_self.getHomeVideo();//首屏视频
		_self.getDownload();//下载
		_self.getPcDownload();//获得pc下载链接
		_self.getPreDownload();//预下载
		_self.getReserve();//下载预约
		_self.getRewardsList();//预约奖励
		_self.getAdBan();//新闻banner
		_self.getNoticeList();//公告
		_self.getActivityList();//活动
		_self.getNewsList();//新闻
		_self.getCompany();//判断不同渠道灰度环境显示的公司名称
	}
});

//main_body
var mainswiper = new Swiper("#main_body .main_swiper", {
	speed: 1000,
	effect: 'fade',
	fadeEffect: {
		crossFade: true,
	},
	eventsTarged: '#main_body .main_swiper',
	direction: "vertical",
	hashNavigation: {
		watchState: true,
	},
	slideClass: 'main_boxs',
	mousewheel: true,
	on: {
		init: function () {
			this.emit("transitionStart");
			$("body").removeClass("disabled");
		},
		transitionEnd: function () {
			if (this.activeIndex == 2) {
				$("#FEATURES").addClass("ani-features");
				var aftimer;
				if (aftimer) { clearTimeout(aftimer); }
				aftimer = setTimeout(function () {
					$("#FEATURES").removeClass("ani-features");
					$("#FEATURES").addClass("ani-features-close");
				}, 3000)
			} else {
				$("#FEATURES").removeClass("ani-features-close");
			}
			var scrollTime;
			if (scrollTime) { clearTimeout(scrollTime); }
			scrollTime = setTimeout(function () {
				$("body").removeClass("disabled");
			}, 1500)
		},
		transitionStart: function () {
			$("body").addClass("disabled");//防止快速滑动页面
			if (this.activeIndex == 0) {
				$(".scroll-tips").addClass("white")
			} else {
				$(".scroll-tips").removeClass("white")
			}
			// if (this.activeIndex == 1) {
			// 	$("#ani-show").addClass("ANI");
			// } else {
			// 	$("#ani-show").removeClass("ANI")
			// }
			if (this.activeIndex == 5) {
				$("#App").addClass("endFOOTshow");
			} else {
				$("#App").removeClass("endFOOTshow");
			}
			//右上角表盘效果
			if (this.activeIndex != 5) {
				var dial = this.activeIndex * 360 / 6
				$(".dial").css("transform", "rotate(" + dial + "deg)");
				app.menuActiveIndex = this.activeIndex;
			}
			if (this.activeIndex == 4 || this.activeIndex == 5) {
				$("#NEWS").addClass("news-ani");
			} else {
				$("#NEWS").removeClass("news-ani");
			}
		}
	}
});

//menu 点击导航
$("menu li").click(function () {
	var e = $(this).index()
	mainswiper.slideTo(e, 1000, false)
});

function load_resources() {
	if (app.moments.pv.length == 0) {
		app.getPVList();
	}
	if (app.moments.cartoon.list.length == 0) {
		app.getCartoonList();//漫画
		app.cartoonListScript();//漫画目录
	}
	if (app.moments.music.length == 0) {
		app.getMusic();//音乐
		var timer2 = setTimeout(function () {
			app.musicBoxScript();
			clearTimeout(timer2)
		}, 2000)
	}
}

if (mainswiper.activeIndex != 0 || mainswiper.activeIndex != 1 || mainswiper.activeIndex != 2) {
	uploadPage(mainswiper.activeIndex);
}
if (mainswiper.activeIndex == 3) {
	load_resources();
}

mainswiper.on('transitionStart', function () {
	uploadPage(mainswiper.activeIndex);
	if (mainswiper.activeIndex == 3) {
		load_resources();
	}
	//游戏特色 离开页面就暂停自动播放及回到第一张
	if (mainswiper.activeIndex != 2) {
		var ftimera;
		if (ftimera) { clearTimeout(ftimera) }
		ftimera = setTimeout(() => {
			featureSwiper.autoplay.stop();
			featureSwiper.slideToLoop(0, 0, false);
		}, 1000)
	} else {
		var ftimerb;
		if (ftimerb) { clearTimeout(ftimerb) }
		ftimerb = setTimeout(() => {
			featureSwiper.autoplay.start();
		}, 3000)
	}
	//队员介绍 离开页面就回到第一张
	if (mainswiper.activeIndex != 1) {
		var ftimerc;
		if (ftimerc) { clearTimeout(ftimerc) }
		ftimerc = setTimeout(() => {
			teamSwiper.slideToLoop(0, 0, false);
			if (teamSwiper.isBeginning) {
				$(".team-btnprev,.team-btnnext_last").hide();
				$(".team-btnprev_last,.team-btnnext").show();
			}
		}, 1000)
	}
});

//鼠标
function mouseMove(e) {
	let mouseX = e.clientX + 'px'
	let mouseY = e.clientY + 'px'
	let mouseCursor = document.querySelector('.mouse')
	mouseCursor.style.left = mouseX
	mouseCursor.style.top = mouseY
}
window.addEventListener('mousemove', mouseMove);

//视觉
var scene = document.getElementById('App');
var parallax = new Parallax(scene, {
	limitX: 60,
	limitY: 60,
	frictionY: 0.05
});

//关闭视频
function videoClose() {
	$(".popUp-videoShow").removeClass("show")
	setTimeout(() => {
		$(".popUp-videoShow").remove();
	}, 500)
}

//上报页面
function uploadPage(num) {
	if (num == 0) {
		tracker.expose_page('零区大门', '');
	}
	// if (num == 1) {
	// 	tracker.expose_page('预约奖励', '');
	// }
	if (num == 1) {
		var name = $("#main-0").data("kinds")
		tracker.expose_page('队员介绍', name);
	}
	if (num == 2) {
		$("#FEATURES .swiper-slide").each(function () {
			var index = $(this).data("swiper-slide-index")
			if (index == 0) {
				var name = $(this).data("kinds");
				tracker.expose_page('游戏特色', name);
			}
		});
	}
	if (num == 3) {
		tracker.expose_page('光影记录', '');
	}
	if (num == 4) {
		tracker.expose_page('官方情报', '');
	}
}

//获取加载页面时间
function getTiming() {
	setTimeout(() => {
		let t = window.performance.timing;
		let performanceInfo = [
			{ key: "Redirect", desc: "网页重定向的耗时", "value(ms)": t.redirectEnd - t.redirectStart },
			{ key: "AppCache", desc: "检查本地缓存的耗时", "value(ms)": t.domainLookupStart - t.fetchStart },
			{ key: "DNS", desc: "DNS查询的耗时", "value(ms)": t.domainLookupEnd - t.domainLookupStart },
			{ key: "TCP", desc: "TCP链接的耗时", "value(ms)": t.connectEnd - t.connectStart },
			{ key: "Waiting(TTFB)", desc: "从客户端发起请求到接收响应的时间", "value(ms)": t.responseStart - t.requestStart },
			{ key: "Content Download", desc: "下载服务端返回数据的时间", "value(ms)": t.responseEnd - t.responseStart },
			{ key: "HTTP Total Time", desc: "http请求总耗时", "value(ms)": t.responseEnd - t.requestStart },
			{ key: "First Time", desc: "首包时间", "value(ms)": t.responseStart - t.domainLookupStart },
			{ key: "White screen time", desc: "白屏时间", "value(ms)": t.responseEnd - t.fetchStart },
			{ key: "Time to Interactive(TTI)", desc: "首次可交互时间", "value(ms)": t.domInteractive - t.fetchStart },
			{ key: "DOM Parsing", desc: "DOM 解析耗时", "value(ms)": t.domInteractive - t.responseEnd },
			{ key: "DOMContentLoaded", desc: "DOM 加载完成的时间", "value(ms)": t.domInteractive - t.navigationStart },
			{ key: "Loaded", desc: "页面load的总耗时", "value": t.loadEventEnd - t.navigationStart }
		]
		var total = Math.round(performanceInfo[12].value / 1000)
		tracker.load_page(total);
	}, 0)
}
tracker.load_page_start(0);//页面加载(默认上报，进入页面就上报)
if (mainswiper.activeIndex == 0) {
	uploadPage(0);
}
window.addEventListener('load', getTiming, false)//加载完内容进行上报

//离开进去页面就上报
document.addEventListener('visibilitychange', () => {
	if (document.visibilityState === 'hidden') {
		tracker.page_leave(0);
	}
	else {
		tracker.load_page_start(0);
	}
});

//视频按钮动画
anim = lottie.loadAnimation({
	container: document.getElementById('focus'),
	autoplay: false,
	loop: true,
	renderer: 'svg',
	path: 'js/plug-in/gun-focus.json'
})

anim.addEventListener('DOMLoaded', function () {
	// 添加发光效果，Lottie 原生不支持，动态加载
	var filter = document.createElementNS("http://www.w3.org/2000/svg", "filter");
	filter.setAttribute("id", "myFilter");

	filter.innerHTML = `
	<feGaussianBlur stdDeviation="10" result="blur" />
		<feMerge>
			<feMergeNode in="blur" />
			<feMergeNode in="SourceGraphic" />
		</feMerge>`
	document.querySelector("#focus svg").appendChild(filter);
	document.querySelector("#focus svg g").setAttribute("filter", "url(#myFilter)");
})

// 进入
function focusEnter() {
	anim.loop = true;
	anim.playSegments([0, 60], true)
	anim.onEnterFrame = function (e) {
		if (e.currentTime >= 50) {
			anim.onEnterFrame = null
			anim.playSegments([50, 60], true)
		}
	}
}

// 离开
function focusLeave() {
	anim.loop = false;
	anim.playSegments([90, 120], true)
}

//百度SEM
function semReport({ msgType = 'custom.event', eventId, deviceId }) {
	const requestOptions = {
		method: 'POST',
		headers: { 'Content-Type': 'application/json' },
		body: JSON.stringify({
			url: location.href,
			// 项目id
			appId: "111111639",
			// 项目对应买量id
			btAppId: "6da88cf1e1a0",
			// 设备id, 用于标识用户, 需要自行在 web 端自动创建并管理唯一 device id 标识
			deviceId,
			// 数据类型, 统一为自定义事件
			msgType,
			// 线索事件id
			eventId
		})
	};
	const requestOptionsDecode = encodeURIComponent(requestOptions.body)
	return fetch('https://sdkserver.seasungame.com/api/clue?body=' + requestOptionsDecode)
		.then(response => response.json());
}

Sentry.init({ dsn: 'https://24be140ea6034a89927143e80a4ddaf4@error-report.xoyo.com/66' });

