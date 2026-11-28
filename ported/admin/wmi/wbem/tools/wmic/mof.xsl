<?xml version="1.0"?> 
<!-- Copyright (c) 2001 Microsoft Corporation -->	
<!--
  PiXP: XP's stylesheet in XSLT 1.0. The original is in the XSL of Internet Explorer 5
  (xmlns:xsl="http://www.w3.org/TR/WD-xsl"), which the msxml3 of this port, Wine's, does not transform. The
  templates and what they write are XP's; changed are the tests (xsl:if and xsl:when with match= patterns,
  [0], end(), $not$), value-of without select, and the blank that was a CDATA section. After each DIV and BR a line end is
  written: WMIC prints nothing at all of a result that has no line end in it (DisplayLargeString), and Wine's
  msxml3 writes none of its own.
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:output encoding="utf-8" omit-xml-declaration="yes"/>



	<!-- Root template selects all children of the CIM/DECLARATIONS tag -->
	
	<xsl:template match="/">
		<xsl:apply-templates select="COMMAND//RESULTS//CIM//CLASS"/>
		<xsl:apply-templates select="COMMAND//RESULTS//CIM//INSTANCE"/>
	</xsl:template>
	
	<!-- CLASS template formats a single CIM non-association class  -->
	
	<xsl:template match="CLASS">
		<DIV CLASS="mofclass">
			<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/><br/><xsl:value-of select="'&#10;'"/></SPAN>
			<SPAN CLASS="mofkeyword">class</SPAN>
			<xsl:apply-templates select="CLASSPATH"/>
			<xsl:if test="@SUPERCLASS">
				<SPAN CLASS="mofsymbol">: </SPAN><xsl:value-of select="@SUPERCLASS"/>
			</xsl:if>
			<BR/><xsl:value-of select="'&#10;'"/>
			<SPAN CLASS="mofsymbol">{</SPAN><BR/><xsl:value-of select="'&#10;'"/>
			<xsl:apply-templates select="PROPERTY"/>
			<xsl:apply-templates select="PROPERTY.ARRAY"/>
			<xsl:apply-templates select="METHOD"/>
			<SPAN CLASS="mofsymbol">};</SPAN>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
	<!-- QUALIFIER template formats a list of qualifier name/value pairs -->
	
	<xsl:template match="QUALIFIER">
		<xsl:if test="not(preceding-sibling::QUALIFIER)"><SPAN CLASS="mofsymbol">[</SPAN></xsl:if>
			<SPAN CLASS="mofqualifier"><xsl:value-of select="@NAME"/></SPAN>
			<SPAN CLASS="mofsymbol">(</SPAN><xsl:apply-templates/><SPAN CLASS="mofsymbol">)</SPAN><xsl:if test="following-sibling::QUALIFIER">,
		</xsl:if>
		<xsl:if test="not(following-sibling::QUALIFIER)"><SPAN CLASS="mofsymbol">]</SPAN>
		</xsl:if>
		
	</xsl:template>
	
	<!-- VALUE template formats a non-array property or qualifier value -->
	
	<xsl:template match="VALUE">
		<xsl:if test="parent::PROPERTY"><SPAN CLASS="mofsymbol">=</SPAN></xsl:if>
		<xsl:choose>
			<xsl:when test="../@TYPE='string' or @VALUETYPE='string'"><SPAN CLASS="mofstring">"<xsl:value-of select="."/>"</SPAN></xsl:when>
			<xsl:when test="../@TYPE='datetime' or @VALUETYPE='datetime'"><SPAN CLASS="mofstring">"<xsl:value-of select="."/>"</SPAN></xsl:when>
			<xsl:when test="../@TYPE='char16' or @VALUETYPE='char16'"><SPAN CLASS="mofchar">'<xsl:value-of select="."/>'</SPAN></xsl:when>
			<xsl:otherwise><SPAN CLASS="mofvalue"><xsl:value-of select="."/></SPAN></xsl:otherwise>
		</xsl:choose>
	</xsl:template>
	
	<!-- CLASSPATH template -->
	<xsl:template match="CLASSPATH">
		<xsl:value-of select="@CLASSNAME"/>
	</xsl:template>
	
	<!-- PROPERTY template formats a single CIM non-array property  -->
	
	<xsl:template match="PROPERTY">
	    <DD>
		<DIV CLASS="mofproperty">
		<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/></SPAN>
		<SPAN CLASS="mofkeyword"><xsl:value-of select="@TYPE"/></SPAN>
		<SPAN CLASS="mofproperty"><xsl:value-of select="@NAME"/></SPAN>
		<xsl:apply-templates select="VALUE"/>
		<SPAN CLASS="mofsymbol">;</SPAN><BR/><xsl:value-of select="'&#10;'"/>
		</DIV><xsl:value-of select="'&#10;'"/>
		</DD>
	</xsl:template>
	
	<!-- PROPERTY.ARRAY template formats a single CIM array property  -->
	
	<xsl:template match="PROPERTY.ARRAY">
	    <DD>
		<DIV CLASS="mofproperty">
		<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/></SPAN>
		<SPAN CLASS="mofkeyword"><xsl:value-of select="@TYPE"/></SPAN>
		<SPAN CLASS="mofproperty"><xsl:value-of select="@NAME"/></SPAN>
		<SPAN CLASS="mofsymbol">[</SPAN><xsl:value-of select="@ARRAYSIZE"/><SPAN CLASS="mofsymbol">]</SPAN>
		<xsl:apply-templates select="VALUE.INDEXED"/><SPAN CLASS="mofsymbol">;</SPAN><BR/><xsl:value-of select="'&#10;'"/>
		</DIV><xsl:value-of select="'&#10;'"/>
		</DD>
	</xsl:template>
	
	<!-- METHOD template formats a single CIM method  -->
	
	<xsl:template match="METHOD">
		<DIV CLASS="mofmethod">
		<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/></SPAN>
		<SPAN CLASS="mofkeyword"><xsl:value-of select="@TYPE"/></SPAN>
		<SPAN CLASS="mofmethod"><xsl:value-of select="@NAME"/></SPAN>
		<SPAN CLASS="mofsymbol">(</SPAN>
		<xsl:apply-templates select="METHODPARAMETER"/>
		<SPAN CLASS="mofsymbol">);</SPAN>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
	<!-- METHOD.PARAMETER template formats a single CIM method parameter  -->
	
	<xsl:template match="METHODPARAMETER">
		<DIV CLASS="mofmethodparameter">
		<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/></SPAN>
		<xsl:choose>
			<xsl:when test="PARAMETER">
				<SPAN CLASS="mofkeyword"><xsl:value-of select="PARAMETER/@TYPE"/></SPAN>
			</xsl:when>
			<xsl:when test="PARAMETER.REFERENCE[not(@REFERENCECLASS)]">
				<SPAN CLASS="mofkeyword">object ref</SPAN>
			</xsl:when>
			<xsl:when test="PARAMETER.REFERENCE/@REFERENCECLASS">
				<SPAN CLASS="mofkeyword"><xsl:value-of select="PARAMETER.REFERENCE/@REFERENCECLASS"/> ref</SPAN>
			</xsl:when>
		</xsl:choose>
		<xsl:value-of select="@NAME"/><xsl:if test="following-sibling::METHODPARAMETER"><SPAN CLASS="mofsymbol">,</SPAN>
		</xsl:if>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
	
	
	
	<!-- INSTANCE template formats a single CIM non-association instance  -->
	
	<xsl:template match="INSTANCE">
		<DIV CLASS="mofinstance">
			<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/><br/><xsl:value-of select="'&#10;'"/></SPAN>
			<SPAN CLASS="mofkeyword">instance of</SPAN>
			<xsl:value-of select="@CLASSNAME"/>
			<SPAN CLASS="mofsymbol">{</SPAN><BR/><xsl:value-of select="'&#10;'"/>
			<DL>
			<xsl:apply-templates select="PROPERTY"/>
			<xsl:apply-templates select="PROPERTY.ARRAY"/>
			</DL>
			<SPAN CLASS="mofsymbol">};</SPAN>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
	<!-- INSTANCEPATH template -->
	<xsl:template match="INSTANCEPATH">
		<xsl:value-of select="@CLASSNAME"/>
	</xsl:template>
	
	<!-- VALUE.REFERENCE template formats a reference property value -->
	<xsl:template match="VALUE.REFERENCE">
		<SPAN CLASS="mofsymbol">=</SPAN>
		<SPAN CLASS="mofstring">"<xsl:apply-templates/>"</SPAN>
	</xsl:template>
	
	<xsl:template match="VALUE.REFERENCE/CLASSPATH">
		<xsl:apply-templates select="NAMESPACEPATH"/>:<xsl:value-of select="@CLASSNAME"/>
	</xsl:template>
	
	<xsl:template match="VALUE.REFERENCE/INSTANCEPATH">
		<xsl:apply-templates select="NAMESPACEPATH"/>:<xsl:value-of select="@CLASSNAME"/>.<xsl:apply-templates select="KEYBINDING"/>
	</xsl:template>
	
	<!-- NAMESPACEPATH template formats a reference property value -->
	<xsl:template match="NAMESPACEPATH">
		<xsl:if test="HOST">//<xsl:value-of select="HOST"/></xsl:if><xsl:apply-templates select="NAMESPACE"/>
	</xsl:template>
	
	<xsl:template match="NAMESPACE">/<xsl:value-of select="@NAME"/><xsl:apply-templates select="NAMESPACE"/></xsl:template>
	
	<!-- KEYBINDING template formats a reference property value -->
	<xsl:template match="KEYBINDING">
		<xsl:value-of select="@NAME"/>=<xsl:apply-templates/><xsl:if test="following-sibling::KEYBINDING">,</xsl:if>
	</xsl:template>
	
	<xsl:template match="KEYVALUE">
		<xsl:choose>
			<xsl:when test="../@TYPE='string' or @VALUETYPE='string'"><SPAN CLASS="mofstring">"<xsl:value-of select="."/>"</SPAN></xsl:when>
			<xsl:when test="../@TYPE='datetime' or @VALUETYPE='datetime'"><SPAN CLASS="mofstring">"<xsl:value-of select="."/>"</SPAN></xsl:when>
			<xsl:when test="../@TYPE='char16' or @VALUETYPE='char16'"><SPAN CLASS="mofchar">"<xsl:value-of select="."/>"</SPAN></xsl:when>
			<xsl:otherwise><SPAN CLASS="mofvalue"><xsl:value-of select="."/></SPAN></xsl:otherwise>
		</xsl:choose>
	</xsl:template>
	
	<xsl:template match="KEYVALUE.REFERENCE">
		<SPAN CLASS="mofstring">"<xsl:apply-templates/>"</SPAN>
	</xsl:template>
	
	<!-- ASSOCIATION.CLASS template formats a single CIM association class  -->
	
	<xsl:template match="ASSOCIATION.CLASS">
		<DIV CLASS="mofclass">
			<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/><br/><xsl:value-of select="'&#10;'"/></SPAN>
			<SPAN CLASS="mofkeyword">class</SPAN>
			<xsl:apply-templates select="CLASSPATH"/>
			<xsl:if test="@SUPERCLASS">
				<SPAN CLASS="mofsymbol">: </SPAN><xsl:value-of select="@SUPERCLASS"/>
			</xsl:if>
			<BR/><xsl:value-of select="'&#10;'"/>
			<SPAN CLASS="mofsymbol">{</SPAN><BR/><xsl:value-of select="'&#10;'"/>
			<xsl:apply-templates select="REFERENCE"/>
			<xsl:apply-templates select="PROPERTY"/>
			<xsl:apply-templates select="PROPERTY.ARRAY"/>
			<xsl:apply-templates select="METHOD"/>
			<SPAN CLASS="mofsymbol">};</SPAN>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
	<!-- REFERENCE template formats a single CIM reference property  -->
	
	<xsl:template match="REFERENCE">
		<DIV CLASS="mofproperty">
		<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/></SPAN>
		<SPAN CLASS="mofkeyword">
		<xsl:choose>
			<xsl:when test="@REFERENCECLASS"><xsl:value-of select="@REFERENCECLASS"/> ref</xsl:when>
			<xsl:otherwise>object ref</xsl:otherwise>
		</xsl:choose>
		</SPAN>
		<SPAN CLASS="mofproperty"><xsl:value-of select="@role"/></SPAN>
		<xsl:apply-templates select="VALUE.REFERENCE"/>
		<SPAN CLASS="mofsymbol">;</SPAN><BR/><xsl:value-of select="'&#10;'"/>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
	<!-- ASSOCIATION.INSTANCE template formats a single CIM association instance  -->
	
	<xsl:template match="ASSOCIATION.INSTANCE">
		<DIV CLASS="mofinstance">
			<SPAN CLASS="mofqualifierset"><xsl:value-of select="' '"/><xsl:apply-templates select="QUALIFIER"/><br/><xsl:value-of select="'&#10;'"/></SPAN>
			<SPAN CLASS="mofkeyword">instance of</SPAN>
			<xsl:apply-templates select="INSTANCEPATH"/>
			<SPAN CLASS="mofsymbol">{</SPAN><BR/><xsl:value-of select="'&#10;'"/>
			<xsl:apply-templates select="REFERENCE"/>
			<xsl:apply-templates select="PROPERTY"/>
			<xsl:apply-templates select="PROPERTY.ARRAY"/>
			<SPAN CLASS="mofsymbol">};</SPAN>
		</DIV><xsl:value-of select="'&#10;'"/>
	</xsl:template>
	
</xsl:stylesheet>

